# Local development server - a stand-in for the ESP32 web server.
#
# Serves the web UI from web/ and implements the same REST API as the ESP32,
# so the page can be developed and tested on a PC.
#
#   GET    /api/trades                  -> list of trades
#   POST   /api/trades                  -> add a trade, returns it with an id
#   DELETE /api/trades/{id}             -> delete a trade
#   GET    /api/search?type=STOCK&q=... -> symbol search (Yahoo / CoinGecko)
#   GET    /api/portfolio               -> positions + totals with current prices
#   POST   /api/trades/import           -> replace ALL trades with a backup
#   GET    /api/settings                -> { hideAmounts }
#   PUT    /api/settings                -> change settings (the board also hides
#                                          the amounts on its display)
#
# Trades are stored in dev-data/trades.json (ignored by git).
# USD trades get the EUR/USD rate of their date from Frankfurter (usdPerEur).
# Adds and deletes are validated by the C++ portfolio logic (portfolio_cli),
# e.g. you can't sell more than you held on that date.
#
# Usage (from the project root):
#   ./scripts/build_cli.sh            (Git Bash, once / after C++ changes)
#   powershell -ExecutionPolicy Bypass -File scripts/dev_server.ps1
# Then open http://localhost:8080/ in a browser. Stop with Ctrl+C.

param(
    [int]$Port = 8080,
    [string]$DataDir = ""   # default: dev-data/ in the project root
)

$ErrorActionPreference = "Stop"

# Known PowerShell 5.1 quirk: without this, ConvertTo-Json sometimes turns
# arrays into {"value":[...],"Count":n} instead of plain [...].
Remove-TypeData System.Array -ErrorAction SilentlyContinue

$root      = Split-Path -Parent $PSScriptRoot
$webRoot   = [IO.Path]::GetFullPath((Join-Path $root "web"))
$dataDir   = if ($DataDir) { $DataDir } else { Join-Path $root "dev-data" }
$tradesFile = Join-Path $dataDir "trades.json"

# The C++ portfolio logic, compiled for the PC (see tools/portfolio_cli).
$cliPath = Join-Path $root "build\portfolio_cli.exe"
if (-not (Test-Path $cliPath)) {
    Write-Host "build\portfolio_cli.exe not found. Build it first (in Git Bash): ./scripts/build_cli.sh" -ForegroundColor Red
    exit 1
}

# Windows PowerShell 5.1 does not enable TLS 1.2 by default; HTTPS APIs need it.
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

# Yahoo rejects requests without a browser-like User-Agent (HTTP 429).
$userAgent = "Mozilla/5.0"

# API keys come from include/secrets.h - the same file the ESP32 firmware uses.
# Returns $null if the file or the key is missing, or still a placeholder.
function Read-Secret([string]$name) {
    $path = Join-Path $root "include\secrets.h"
    if (-not (Test-Path $path)) { return $null }
    $m = [regex]::Match([IO.File]::ReadAllText($path), "#define\s+$name\s+`"([^`"]*)`"")
    if (-not $m.Success -or $m.Groups[1].Value -like "your-*") { return $null }
    return $m.Groups[1].Value
}
$twelveDataKey = Read-Secret "TWELVE_DATA_API_KEY"
$coinGeckoKey  = Read-Secret "COINGECKO_API_KEY"
if (-not $twelveDataKey) {
    Write-Host "No TWELVE_DATA_API_KEY in include/secrets.h - US stock prices will come from Yahoo." -ForegroundColor Yellow
}

$contentTypes = @{
    ".html" = "text/html; charset=utf-8"
    ".css"  = "text/css; charset=utf-8"
    ".js"   = "application/javascript; charset=utf-8"
    ".json" = "application/json; charset=utf-8"
    ".png"  = "image/png"
    ".jpg"  = "image/jpeg"
    ".jpeg" = "image/jpeg"
    ".webp" = "image/webp"
    ".ico"  = "image/x-icon"
}

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

function Send-Response($ctx, [int]$status, [byte[]]$body, [string]$contentType) {
    $res = $ctx.Response
    $res.StatusCode = $status
    if ($contentType) { $res.ContentType = $contentType }
    $res.ContentLength64 = $body.Length
    $res.OutputStream.Write($body, 0, $body.Length)
    $res.OutputStream.Close()
}

function Send-Text($ctx, [int]$status, [string]$text) {
    Send-Response $ctx $status ([Text.Encoding]::UTF8.GetBytes($text)) "text/plain; charset=utf-8"
}

function Send-Json($ctx, [int]$status, $data) {
    # -InputObject keeps single-element arrays as arrays ([...]) in PS 5.1.
    $json = ConvertTo-Json -InputObject $data -Depth 5 -Compress
    Send-Response $ctx $status ([Text.Encoding]::UTF8.GetBytes($json)) $contentTypes[".json"]
}

function Read-Body($ctx) {
    $reader = New-Object IO.StreamReader($ctx.Request.InputStream, [Text.Encoding]::UTF8)
    try { return $reader.ReadToEnd() } finally { $reader.Close() }
}

function Get-Trades {
    if (-not (Test-Path $tradesFile)) { return @() }
    $text = [IO.File]::ReadAllText($tradesFile)
    if (-not $text.Trim()) { return @() }
    # In PS 5.1 ConvertFrom-Json emits a JSON array as ONE object; piping it
    # through ForEach-Object unrolls it into individual trades.
    return @(ConvertFrom-Json $text | ForEach-Object { $_ })
}

function Save-Trades($trades) {
    if (-not (Test-Path $dataDir)) { New-Item -ItemType Directory $dataDir | Out-Null }
    $json = ConvertTo-Json -InputObject @($trades) -Depth 5
    [IO.File]::WriteAllText($tradesFile, $json)   # UTF-8 without BOM
}

# ---------------------------------------------------------------------------
# API handlers
# ---------------------------------------------------------------------------

# Returns an error message, or $null if the trade is valid.
# The ESP32 will do the same checks - never trust data coming from a client.
function Test-Trade($t) {
    if ($t.side -notin @("BUY", "SELL"))                   { return "side must be BUY or SELL" }
    if ($t.assetType -notin @("STOCK", "CRYPTO", "GOLD"))  { return "invalid assetType" }
    if (-not $t.symbol -or -not $t.priceId)                { return "symbol and priceId are required" }
    if (-not ($t.qty -gt 0))                               { return "qty must be > 0" }
    if (-not ($t.price -gt 0))                             { return "price must be > 0" }
    if ($t.currency -notin @("USD", "EUR"))                { return "currency must be USD or EUR" }
    if ($t.date -notmatch '^\d{4}-\d{2}-\d{2}$')          { return "date must be YYYY-MM-DD" }
    # fee is optional (older clients don't send it), but never negative
    if ($null -ne $t.fee -and -not ($t.fee -ge 0))         { return "fee must be 0 or more" }
    return $null
}

# --- EUR/USD rate on a trade date (Frankfurter) ---

# Rates of past dates never change, so each date is fetched only once.
$fxCache = @{}

function Get-UsdPerEur([string]$date) {
    if (-not $fxCache.ContainsKey($date)) {
        # For weekends/holidays Frankfurter returns the last working day's rate.
        $r = Invoke-RestMethod -UseBasicParsing "https://api.frankfurter.dev/v1/$($date)?base=EUR&symbols=USD"
        $fxCache[$date] = [double]$r.rates.USD
        Write-Host "  EUR/USD on $date = $($fxCache[$date]) (Frankfurter, rate date $($r.date))"
    }
    return $fxCache[$date]
}

# USD trades need the rate of their date. Fills it in where missing
# (e.g. trades saved before this feature existed).
function Add-MissingRates($trades) {
    foreach ($t in $trades) {
        if ($t.currency -eq "USD" -and -not ($t.usdPerEur -gt 0)) {
            $t | Add-Member -NotePropertyName usdPerEur -NotePropertyValue (Get-UsdPerEur $t.date) -Force
        }
    }
}

# --- Current market prices ---
#
# Each source returns quotes as @{ priceId = @{ price = ...; currency = "USD"|"EUR" } }.
# Results are cached for a short time, so reloading the page doesn't spend
# API quota (Twelve Data: 800 credits/day, 1 credit per symbol).

$cacheSeconds = 120
$cache = @{}

function Get-Cached([string]$key, [scriptblock]$fetch) {
    $entry = $cache[$key]
    if ($entry -and ((Get-Date) - $entry.time).TotalSeconds -lt $cacheSeconds) {
        return $entry.value
    }
    $value = & $fetch
    $cache[$key] = @{ time = Get-Date; value = $value }
    return $value
}

function Get-FxToday {
    Get-Cached "fx" {
        $r = Invoke-RestMethod -UseBasicParsing "https://api.frankfurter.dev/v1/latest?base=EUR&symbols=USD"
        [double]$r.rates.USD
    }
}

# CoinGecko gives USD and EUR, so we take the one the position uses (no conversion).
function Get-CryptoQuotes([string[]]$ids, $currencyOf) {
    $data = Get-Cached "crypto:$($ids -join ',')" {
        $url = "https://api.coingecko.com/api/v3/simple/price?ids=$($ids -join ',')&vs_currencies=usd,eur"
        $headers = @{}
        if ($coinGeckoKey) { $headers["x-cg-demo-api-key"] = $coinGeckoKey }
        Invoke-RestMethod -UseBasicParsing -Headers $headers $url
    }
    $quotes = @{}
    foreach ($id in $ids) {
        $cur = $currencyOf[$id]
        $price = $data.$id.($cur.ToLower())
        if ($price) { $quotes[$id] = @{ price = [double]$price; currency = $cur } }
    }
    return $quotes
}

function Get-GoldQuote {
    $r = Get-Cached "gold" { Invoke-RestMethod -UseBasicParsing "https://api.gold-api.com/price/XAU" }
    return @{ XAU = @{ price = [double]$r.price; currency = "USD" } }   # per troy ounce
}

# Twelve Data: one request for all US symbols. Prices come as strings, and the
# response shape differs for one symbol vs. several (same as the C++ parser).
function Get-TwelveDataQuotes([string[]]$symbols) {
    $r = Get-Cached "td:$($symbols -join ',')" {
        Invoke-RestMethod -UseBasicParsing "https://api.twelvedata.com/price?symbol=$($symbols -join ',')&apikey=$twelveDataKey"
    }
    if ($r.status -eq "error") { throw "Twelve Data: $($r.message)" }
    $quotes = @{}
    foreach ($s in $symbols) {
        $p = if ($symbols.Count -eq 1) { $r.price } else { $r.$s.price }
        if ($p) { $quotes[$s] = @{ price = [double]$p; currency = "USD" } }
    }
    return $quotes
}

# Yahoo: one request per symbol. The response says which currency the price is in.
function Get-YahooQuote([string]$symbol) {
    $r = Get-Cached "yahoo:$symbol" {
        Invoke-RestMethod -UseBasicParsing -UserAgent $userAgent `
            "https://query1.finance.yahoo.com/v8/finance/chart/$($symbol)?range=1d&interval=1d"
    }
    $meta = $r.chart.result[0].meta
    # Only USD/EUR are supported; e.g. London ETFs quoted in GBp are skipped.
    if ($meta.currency -notin @("USD", "EUR")) { return @{} }
    return @{ $symbol = @{ price = [double]$meta.regularMarketPrice; currency = $meta.currency } }
}

# Runs one price source; a failing API only leaves its own assets without a price.
function Add-Quotes($quotes, [string]$source, [scriptblock]$fetch) {
    try {
        $result = & $fetch
        foreach ($k in $result.Keys) { $quotes[$k] = $result[$k] }
    } catch {
        Write-Host "  price source $source failed: $($_.Exception.Message)" -ForegroundColor Yellow
    }
}

# Fetches today's EUR/USD rate and prices for all OPEN positions.
function Get-MarketData($trades) {
    # Net quantity per asset, to skip closed positions (no price needed).
    $net = @{}; $typeOf = @{}; $currencyOf = @{}
    foreach ($t in $trades) {
        $sign = if ($t.side -eq "BUY") { 1 } else { -1 }
        $net[$t.priceId] = [double]$net[$t.priceId] + $sign * [double]$t.qty
        $typeOf[$t.priceId] = $t.assetType
        $currencyOf[$t.priceId] = $t.currency
    }
    $open = @($net.Keys | Where-Object { $net[$_] -gt 1e-9 })

    $crypto = @($open | Where-Object { $typeOf[$_] -eq "CRYPTO" })
    $stocks = @($open | Where-Object { $typeOf[$_] -eq "STOCK" })
    $us     = @($stocks | Where-Object { -not $_.Contains(".") })   # AAPL -> US
    $eu     = @($stocks | Where-Object { $_.Contains(".") })        # VWCE.DE -> Europe

    $quotes = @{}
    if ($crypto.Count) { Add-Quotes $quotes "CoinGecko" { Get-CryptoQuotes $crypto $currencyOf } }
    if ($open -contains "XAU") { Add-Quotes $quotes "gold-api" { Get-GoldQuote } }
    if ($us.Count -and $twelveDataKey) { Add-Quotes $quotes "Twelve Data" { Get-TwelveDataQuotes $us } }
    # Without a Twelve Data key, US stocks also come from Yahoo.
    $yahoo = if ($twelveDataKey) { $eu } else { $stocks }
    foreach ($s in $yahoo) { Add-Quotes $quotes "Yahoo $s" { Get-YahooQuote $s } }

    return @{ usdPerEur = (Get-FxToday); quotes = $quotes }
}

function Invoke-GetPortfolio($ctx) {
    $trades = @(Get-Trades)
    Add-MissingRates $trades
    $market = Get-MarketData $trades

    $tradesTmp = [IO.Path]::GetTempFileName()
    $marketTmp = [IO.Path]::GetTempFileName()
    try {
        [IO.File]::WriteAllText($tradesTmp, (ConvertTo-Json -InputObject @($trades) -Depth 5))
        [IO.File]::WriteAllText($marketTmp, (ConvertTo-Json -InputObject $market -Depth 5))
        $output = (& $cliPath portfolio $tradesTmp $marketTmp) -join ""
    } finally {
        Remove-Item $tradesTmp, $marketTmp -ErrorAction SilentlyContinue
    }
    # The C++ output is already the JSON we want to send.
    $status = if ((ConvertFrom-Json $output).ok) { 200 } else { 500 }
    Send-Response $ctx $status ([Text.Encoding]::UTF8.GetBytes($output)) $contentTypes[".json"]
}

# --- Ledger validation, done by the C++ code (build/portfolio_cli.exe) ---

# Returns $null if the trade list is valid, otherwise the error message.
function Test-Ledger($trades) {
    $tmp = [IO.Path]::GetTempFileName()
    try {
        [IO.File]::WriteAllText($tmp, (ConvertTo-Json -InputObject @($trades) -Depth 5))
        $output = & $cliPath validate $tmp
        $result = ConvertFrom-Json ($output -join "")
        if ($result.ok) { return $null }
        return $result.error
    } finally {
        Remove-Item $tmp -ErrorAction SilentlyContinue
    }
}

function Invoke-AddTrade($ctx) {
    $trade = ConvertFrom-Json (Read-Body $ctx)
    $err = Test-Trade $trade
    if ($err) { Send-Text $ctx 400 $err; return }

    $trades = @(Get-Trades)   # @() - a 1-item result would otherwise be unwrapped
    $nextId = 1
    if ($trades.Count -gt 0) { $nextId = ($trades | Measure-Object -Property id -Maximum).Maximum + 1 }

    # Build the stored object explicitly, so unknown fields from the client are dropped.
    $saved = [pscustomobject][ordered]@{
        id = [int]$nextId; side = $trade.side; assetType = $trade.assetType
        symbol = $trade.symbol; name = $trade.name; priceId = $trade.priceId
        qty = [double]$trade.qty; price = [double]$trade.price
        currency = $trade.currency; date = $trade.date
        fee = if ($null -ne $trade.fee) { [double]$trade.fee } else { 0.0 }   # optional
    }

    $candidate = @($trades) + $saved
    try {
        Add-MissingRates $candidate
    } catch {
        Send-Text $ctx 502 "Could not get the EUR/USD rate for $($trade.date): $($_.Exception.Message)"
        return
    }

    # Would the portfolio still be valid with this trade? (e.g. no overselling)
    $err = Test-Ledger $candidate
    if ($err) { Send-Text $ctx 400 $err; return }

    Save-Trades $candidate
    Send-Json $ctx 201 $saved
}

function Invoke-DeleteTrade($ctx, [int]$id) {
    $trades = @(Get-Trades)   # @() - a 1-item result would otherwise be unwrapped
    $remaining = @($trades | Where-Object { $_.id -ne $id })
    if ($remaining.Count -eq $trades.Count) { Send-Text $ctx 404 "trade $id not found"; return }

    # Would the portfolio still be valid without it? (e.g. a later sell needs this buy)
    Add-MissingRates $remaining
    $err = Test-Ledger $remaining
    if ($err) { Send-Text $ctx 400 "Can't delete: without it, $err"; return }

    Save-Trades $remaining
    Send-Response $ctx 204 ([byte[]]@()) $null
}

# Restores a backup: replaces ALL trades, but only if the whole list is valid.
function Invoke-ImportTrades($ctx) {
    $trades = @(ConvertFrom-Json (Read-Body $ctx) | ForEach-Object { $_ })
    $ids = @{}
    foreach ($t in $trades) {
        $err = Test-Trade $t
        if ($err) { Send-Text $ctx 400 "Backup not imported: trade #$($t.id): $err"; return }
        if (-not ($t.id -gt 0)) { Send-Text $ctx 400 "Backup not imported: every trade needs an id > 0"; return }
        if ($ids.ContainsKey([int]$t.id)) { Send-Text $ctx 400 "Backup not imported: trade id $($t.id) is used twice"; return }
        $ids[[int]$t.id] = $true
    }
    try {
        Add-MissingRates $trades
    } catch {
        Send-Text $ctx 502 "Could not get an EUR/USD rate: $($_.Exception.Message)"
        return
    }
    $err = Test-Ledger $trades
    if ($err) { Send-Text $ctx 400 "Backup not imported: $err"; return }

    Save-Trades $trades
    Send-Json $ctx 200 ([ordered]@{ imported = $trades.Count })
}

# --- Settings (the board keeps them in /settings.json) ---

$settingsFile = Join-Path $dataDir "settings.json"

function Get-Settings {
    $settings = [ordered]@{ hideAmounts = $false }
    if (Test-Path $settingsFile) {
        $saved = ConvertFrom-Json ([IO.File]::ReadAllText($settingsFile))
        if ($saved.hideAmounts -is [bool]) { $settings.hideAmounts = $saved.hideAmounts }
    }
    return $settings
}

function Invoke-SaveSettings($ctx) {
    $changes = ConvertFrom-Json (Read-Body $ctx)
    $settings = Get-Settings
    if ($null -ne $changes.hideAmounts) {
        if ($changes.hideAmounts -isnot [bool]) { Send-Text $ctx 400 "hideAmounts must be true or false"; return }
        $settings.hideAmounts = $changes.hideAmounts
    }
    if (-not (Test-Path $dataDir)) { New-Item -ItemType Directory $dataDir | Out-Null }
    [IO.File]::WriteAllText($settingsFile, (ConvertTo-Json -InputObject $settings -Compress))
    Send-Json $ctx 200 $settings
}

function Invoke-Search($ctx) {
    $type  = $ctx.Request.QueryString["type"]
    $query = $ctx.Request.QueryString["q"]
    if (-not $query -or $query.Length -lt 2) { Send-Json $ctx 200 @(); return }
    $q = [Uri]::EscapeDataString($query)

    if ($type -eq "CRYPTO") {
        $r = Invoke-RestMethod -UseBasicParsing "https://api.coingecko.com/api/v3/search?query=$q"
        $items = @($r.coins | Select-Object -First 8 | ForEach-Object {
            [ordered]@{ symbol = $_.symbol; name = $_.name; exchange = ""; priceId = $_.id }
        })
    } else {
        $url = "https://query1.finance.yahoo.com/v1/finance/search?q=$q" +
               "&quotesCount=10&newsCount=0&listsCount=0"
        $r = Invoke-RestMethod -UseBasicParsing -UserAgent $userAgent $url
        # Yahoo also returns futures, options, indices... keep only stocks and ETFs.
        $items = @($r.quotes | Where-Object { $_.quoteType -in @("EQUITY", "ETF") } | ForEach-Object {
            $name = if ($_.longname) { $_.longname } else { $_.shortname }
            [ordered]@{ symbol = $_.symbol; name = $name; exchange = $_.exchDisp; priceId = $_.symbol }
        })
    }
    Send-Json $ctx 200 $items
}

# ---------------------------------------------------------------------------
# Static files (the web UI)
# ---------------------------------------------------------------------------

function Send-StaticFile($ctx, [string]$path) {
    if ($path -eq "/") { $path = "/index.html" }
    $full = [IO.Path]::GetFullPath((Join-Path $webRoot $path.TrimStart("/")))

    # Block "../" tricks that would read files outside web/.
    if (-not $full.StartsWith($webRoot) -or -not (Test-Path $full -PathType Leaf)) {
        Send-Text $ctx 404 "not found"
        return
    }
    $type = $contentTypes[[IO.Path]::GetExtension($full)]
    if (-not $type) { $type = "application/octet-stream" }
    Send-Response $ctx 200 ([IO.File]::ReadAllBytes($full)) $type
}

# ---------------------------------------------------------------------------
# Router + main loop
# ---------------------------------------------------------------------------

function Invoke-Request($ctx) {
    $method = $ctx.Request.HttpMethod
    $path   = $ctx.Request.Url.AbsolutePath

    if     ($path -eq "/api/trades" -and $method -eq "GET")  { Send-Json $ctx 200 @(Get-Trades) }
    elseif ($path -eq "/api/trades" -and $method -eq "POST") { Invoke-AddTrade $ctx }
    elseif ($path -eq "/api/trades/import" -and $method -eq "POST") { Invoke-ImportTrades $ctx }
    elseif ($path -eq "/api/settings" -and $method -eq "GET") { Send-Json $ctx 200 (Get-Settings) }
    elseif ($path -eq "/api/settings" -and $method -eq "PUT") { Invoke-SaveSettings $ctx }
    elseif ($path -match '^/api/trades/(\d+)$' -and $method -eq "DELETE") { Invoke-DeleteTrade $ctx ([int]$Matches[1]) }
    elseif ($path -eq "/api/search" -and $method -eq "GET")  { Invoke-Search $ctx }
    elseif ($path -eq "/api/portfolio" -and $method -eq "GET") { Invoke-GetPortfolio $ctx }
    elseif ($path.StartsWith("/api/"))                       { Send-Text $ctx 404 "unknown endpoint" }
    elseif ($method -eq "GET")                               { Send-StaticFile $ctx $path }
    else                                                     { Send-Text $ctx 405 "method not allowed" }
}

$listener = New-Object Net.HttpListener
$listener.Prefixes.Add("http://localhost:$Port/")
$listener.Start()
Write-Host "Dev server running at http://localhost:$Port/  (Ctrl+C to stop)"

try {
    while ($listener.IsListening) {
        # Wait in short slices so Ctrl+C can interrupt the loop.
        $task = $listener.GetContextAsync()
        while (-not $task.Wait(500)) { }
        $ctx = $task.Result

        $start = Get-Date
        try {
            Invoke-Request $ctx
        } catch {
            Write-Host "  ERROR: $($_.Exception.Message)" -ForegroundColor Red
            try { Send-Text $ctx 500 $_.Exception.Message } catch { }
        }
        $ms = [int]((Get-Date) - $start).TotalMilliseconds
        Write-Host ("{0} {1} -> {2} ({3} ms)" -f $ctx.Request.HttpMethod,
                    $ctx.Request.Url.PathAndQuery, $ctx.Response.StatusCode, $ms)
    }
} finally {
    $listener.Stop()
    Write-Host "Dev server stopped."
}
