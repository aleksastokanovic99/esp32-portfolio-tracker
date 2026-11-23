# Local development server - a stand-in for the ESP32 web server.
#
# Serves the web UI from web/ and implements the same REST API the ESP32
# will implement later, so the page can be developed and tested on a PC.
#
#   GET    /api/trades                  -> list of trades
#   POST   /api/trades                  -> add a trade, returns it with an id
#   DELETE /api/trades/{id}             -> delete a trade
#   GET    /api/search?type=STOCK&q=... -> symbol search (Yahoo / CoinGecko)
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

$contentTypes = @{
    ".html" = "text/html; charset=utf-8"
    ".css"  = "text/css; charset=utf-8"
    ".js"   = "application/javascript; charset=utf-8"
    ".json" = "application/json; charset=utf-8"
    ".png"  = "image/png"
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
    elseif ($path -match '^/api/trades/(\d+)$' -and $method -eq "DELETE") { Invoke-DeleteTrade $ctx ([int]$Matches[1]) }
    elseif ($path -eq "/api/search" -and $method -eq "GET")  { Invoke-Search $ctx }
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
