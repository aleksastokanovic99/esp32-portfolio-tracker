// Portfolio Tracker - phone web UI.
// Plain JavaScript, no frameworks: the files are built into the ESP32 firmware.
//
// REST API (served by the ESP32 and by scripts/dev_server.ps1):
//   GET    /api/trades                  -> [ trade, ... ]
//   POST   /api/trades                  body: trade without id -> saved trade (with id)
//   DELETE /api/trades/{id}             -> 204 No Content
//   GET    /api/search?type=STOCK&q=vw  -> [ { symbol, name, exchange, priceId }, ... ]
//   GET    /api/portfolio               -> positions + totals with current prices
//   POST   /api/trades/import           body: [ trade, ... ] -> { imported: n } (replaces ALL)
//   GET    /api/settings                -> { hideAmounts }
//   PUT    /api/settings                body: { hideAmounts } -> all settings
//
// Trade JSON:
//   { "id": 1, "side": "BUY", "assetType": "STOCK", "symbol": "VWCE.DE",
//     "name": "Vanguard FTSE All-World...", "priceId": "VWCE.DE",
//     "qty": 10, "price": 150.5, "currency": "EUR", "date": "2026-11-23",
//     "fee": 1.25 }
//
// fee = broker commission for the whole trade, in the trade currency (optional).
//
// priceId = the id used to fetch the live price:
//   STOCK  -> Yahoo-style symbol. No suffix (AAPL) = US -> Twelve Data,
//             with exchange suffix (VWCE.DE) = Europe -> Yahoo Finance.
//   CRYPTO -> CoinGecko coin id (e.g. "bitcoin"; the ticker "BTC" is not unique).
//   GOLD   -> "XAU".
//
// GOLD units: qty is in GRAMS, price is per TROY OUNCE (as quoted by markets).

"use strict";

// ---------------------------------------------------------------------------
// API layer
// ---------------------------------------------------------------------------

// When the page is opened as a local file (no ESP32 yet), use a mock backend
// that stores trades in the browser's localStorage.
const USE_MOCK = location.protocol === "file:";

const realApi = {
    async listTrades() {
        const res = await fetch("/api/trades");
        if (!res.ok) throw new Error(`Server error ${res.status}`);
        return res.json();
    },
    async addTrade(trade) {
        const res = await fetch("/api/trades", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify(trade),
        });
        if (!res.ok) throw new Error(await res.text() || `Server error ${res.status}`);
        return res.json();
    },
    async deleteTrade(id) {
        const res = await fetch(`/api/trades/${id}`, { method: "DELETE" });
        if (!res.ok) throw new Error(await res.text() || `Server error ${res.status}`);
    },
    async getPortfolio() {
        const res = await fetch("/api/portfolio");
        if (!res.ok) throw new Error(`Server error ${res.status}`);
        return res.json();
    },
    // The ESP32 forwards the search to Yahoo / CoinGecko. The browser can't
    // call Yahoo directly because Yahoo doesn't allow cross-origin (CORS) requests.
    async searchSymbols(type, query) {
        const res = await fetch(`/api/search?type=${type}&q=${encodeURIComponent(query)}`);
        if (!res.ok) throw new Error(`Search failed (${res.status})`);
        return res.json();
    },
    // Backup restore: replaces ALL trades (the server checks the whole list first).
    async importTrades(trades) {
        const res = await fetch("/api/trades/import", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify(trades),
        });
        if (!res.ok) throw new Error(await res.text() || `Server error ${res.status}`);
        return res.json();
    },
    // Settings live on the board, so the display follows them too.
    async getSettings() {
        const res = await fetch("/api/settings");
        if (!res.ok) throw new Error(`Server error ${res.status}`);
        return res.json();
    },
    async saveSettings(changes) {
        const res = await fetch("/api/settings", {
            method: "PUT",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify(changes),
        });
        if (!res.ok) throw new Error(await res.text() || `Server error ${res.status}`);
        return res.json();
    },
};

// A few real Yahoo symbols so stock search can be tried without the ESP32.
const MOCK_STOCKS = [
    { symbol: "AAPL",    name: "Apple Inc.",                         exchange: "NASDAQ" },
    { symbol: "MSFT",    name: "Microsoft Corporation",              exchange: "NASDAQ" },
    { symbol: "NVDA",    name: "NVIDIA Corporation",                 exchange: "NASDAQ" },
    { symbol: "SPY",     name: "SPDR S&P 500 ETF Trust",             exchange: "NYSEArca" },
    { symbol: "VWCE.DE", name: "Vanguard FTSE All-World UCITS ETF",  exchange: "XETRA" },
    { symbol: "VWCE.MI", name: "Vanguard FTSE All-World UCITS ETF",  exchange: "Milan" },
    { symbol: "EUNL.DE", name: "iShares Core MSCI World UCITS ETF",  exchange: "XETRA" },
    { symbol: "SXR8.DE", name: "iShares Core S&P 500 UCITS ETF",     exchange: "XETRA" },
];

const mockApi = {
    KEY: "mockTrades",
    load() { return JSON.parse(localStorage.getItem(this.KEY) || "[]"); },
    save(trades) { localStorage.setItem(this.KEY, JSON.stringify(trades)); },

    async listTrades() { return this.load(); },
    async addTrade(trade) {
        const trades = this.load();
        const nextId = trades.reduce((max, t) => Math.max(max, t.id), 0) + 1;
        const saved = { id: nextId, ...trade };
        trades.push(saved);
        this.save(trades);
        return saved;
    },
    async deleteTrade(id) {
        this.save(this.load().filter((t) => t.id !== id));
    },
    async importTrades(trades) {
        this.save(trades);
        return { imported: trades.length };
    },
    async getSettings() {
        return JSON.parse(localStorage.getItem("mockSettings") || '{"hideAmounts":false}');
    },
    async saveSettings(changes) {
        const settings = { ...(await this.getSettings()), ...changes };
        localStorage.setItem("mockSettings", JSON.stringify(settings));
        return settings;
    },
    async getPortfolio() {
        // PnL needs the C++ logic and live prices - only the server has those.
        throw new Error("Portfolio view needs the dev server (scripts/dev_server.ps1).");
    },
    async searchSymbols(type, query) {
        if (type === "CRYPTO") {
            // CoinGecko allows browser (CORS) requests, so even the mock uses real data.
            const res = await fetch(
                `https://api.coingecko.com/api/v3/search?query=${encodeURIComponent(query)}`);
            if (!res.ok) throw new Error(`Search failed (${res.status})`);
            const data = await res.json();
            return data.coins.slice(0, 8).map((c) => ({
                symbol: c.symbol, name: c.name, exchange: "", priceId: c.id,
            }));
        }
        const q = query.toUpperCase();
        return MOCK_STOCKS
            .filter((s) => s.symbol.includes(q) || s.name.toUpperCase().includes(q))
            .map((s) => ({ ...s, priceId: s.symbol }));
    },
};

const api = USE_MOCK ? mockApi : realApi;

// ---------------------------------------------------------------------------
// Asset-type specific form behaviour
// ---------------------------------------------------------------------------

const ASSET_TYPES = {
    STOCK:  { hint: "Type to search, e.g. AAPL, SPY, VWCE", currency: "USD",
              qtyUnit: "",         priceUnit: "per share" },
    CRYPTO: { hint: "Type to search, e.g. bitcoin, ETH, SOL", currency: "EUR",
              qtyUnit: "",         priceUnit: "per coin" },
    GOLD:   { hint: "Gold (XAU)", currency: "USD",
              qtyUnit: "(grams)",  priceUnit: "per troy oz",
              fixed: { symbol: "XAU", name: "Gold", priceId: "XAU" } },
};

const form = document.getElementById("trade-form");
const assetTypeEl = document.getElementById("asset-type");
const symbolEl = document.getElementById("symbol");
const suggestionsEl = document.getElementById("suggestions");
const hintEl = document.getElementById("symbol-hint");
const currencyEl = document.getElementById("currency");
const errorEl = document.getElementById("form-error");

// The instrument picked from the search results ({symbol, name, priceId}),
// or null while nothing valid is selected.
let selected = null;

function setHint(text, ok = false) {
    hintEl.textContent = text;
    hintEl.classList.toggle("ok", ok);
}

// The fee is in the trade's currency - show which one next to the field.
function updateFeeUnit() {
    document.getElementById("fee-unit").textContent = `(${currencyEl.value})`;
}

function onAssetTypeChange() {
    const cfg = ASSET_TYPES[assetTypeEl.value];
    document.getElementById("qty-unit").textContent = cfg.qtyUnit;
    document.getElementById("price-unit").textContent = cfg.priceUnit;
    currencyEl.value = cfg.currency;   // sensible default, user can still change it
    updateFeeUnit();
    hideSuggestions();

    if (cfg.fixed) {
        selected = cfg.fixed;
        symbolEl.value = cfg.fixed.symbol;
        symbolEl.readOnly = true;
        setHint(cfg.hint, true);
    } else {
        selected = null;
        symbolEl.value = "";
        symbolEl.readOnly = false;
        setHint(cfg.hint);
    }
}

// ---------------------------------------------------------------------------
// Symbol search (autocomplete)
// ---------------------------------------------------------------------------

let searchTimer = null;
let searchSeq = 0;   // ignores responses to older queries that arrive late

function hideSuggestions() {
    suggestionsEl.hidden = true;
    suggestionsEl.innerHTML = "";
}

function showSuggestionInfo(text) {
    suggestionsEl.innerHTML = "";
    const li = document.createElement("li");
    li.className = "info";
    li.textContent = text;
    suggestionsEl.appendChild(li);
    suggestionsEl.hidden = false;
}

function pickSuggestion(item) {
    selected = { symbol: item.symbol.toUpperCase(), name: item.name, priceId: item.priceId };
    symbolEl.value = selected.symbol;
    setHint(`✓ ${item.name}${item.exchange ? " · " + item.exchange : ""}`, true);
    // European listings (symbol with exchange suffix) are usually bought in EUR.
    if (assetTypeEl.value === "STOCK") {
        currencyEl.value = selected.symbol.includes(".") ? "EUR" : "USD";
        updateFeeUnit();
    }
    hideSuggestions();
}

function renderSuggestions(items) {
    if (items.length === 0) {
        showSuggestionInfo("Nothing found 🤷 - check the spelling.");
        return;
    }
    suggestionsEl.innerHTML = "";
    for (const item of items) {
        const li = document.createElement("li");
        li.className = "pick";
        li.innerHTML = `<strong></strong><span class="sub"></span>`;
        li.querySelector("strong").textContent = item.symbol.toUpperCase();
        li.querySelector(".sub").textContent =
            item.exchange ? `${item.name} · ${item.exchange}` : item.name;
        // mousedown fires before the input loses focus (blur would hide the list)
        li.addEventListener("mousedown", (e) => {
            e.preventDefault();
            pickSuggestion(item);
        });
        suggestionsEl.appendChild(li);
    }
    suggestionsEl.hidden = false;
}

function onSymbolInput() {
    // Any edit invalidates the previous pick.
    selected = null;
    setHint(ASSET_TYPES[assetTypeEl.value].hint);

    const query = symbolEl.value.trim();
    clearTimeout(searchTimer);
    if (query.length < 2) {
        hideSuggestions();
        return;
    }
    // Debounce: wait until the user stops typing for 300 ms, so we don't
    // send a request (and spend API quota) for every single keystroke.
    searchTimer = setTimeout(async () => {
        const seq = ++searchSeq;
        showSuggestionInfo("Searching… 🔎");
        try {
            const items = await api.searchSymbols(assetTypeEl.value, query);
            if (seq === searchSeq) renderSuggestions(items);
        } catch (e) {
            if (seq === searchSeq) showSuggestionInfo(e.message);
        }
    }, 300);
}

// ---------------------------------------------------------------------------
// Form handling
// ---------------------------------------------------------------------------

function today() {
    // YYYY-MM-DD in local time (toISOString() would use UTC).
    const d = new Date();
    const pad = (n) => String(n).padStart(2, "0");
    return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`;
}

// Returns an error message, or null if the trade is valid.
function validate(trade) {
    if (!trade.priceId) return "Pick a symbol from the search results.";
    if (!(trade.qty > 0)) return "Quantity must be greater than 0.";
    if (!(trade.price > 0)) return "Price must be greater than 0.";
    if (!(trade.fee >= 0)) return "Fee can't be negative.";
    if (!trade.date) return "Date is required.";
    if (trade.date > today()) return "Date can't be in the future.";
    return null;
}

function showError(message) {
    errorEl.textContent = message;
    errorEl.hidden = !message;
}

async function onSubmit(event) {
    event.preventDefault();   // stop the browser from reloading the page

    const data = new FormData(form);
    const trade = {
        side: data.get("side"),
        assetType: data.get("assetType"),
        symbol: selected?.symbol,
        name: selected?.name,
        priceId: selected?.priceId,
        qty: parseFloat(data.get("qty")),
        price: parseFloat(data.get("price")),
        currency: data.get("currency"),
        date: data.get("date"),
        fee: data.get("fee") === "" ? 0 : parseFloat(data.get("fee")),
    };

    const error = validate(trade);
    if (error) {
        showError(error);
        return;
    }

    try {
        await api.addTrade(trade);
        showError(null);
        form.qty.value = "";
        form.price.value = "";
        form.fee.value = "";
        await refreshAll();
    } catch (e) {
        showError(e.message);
    }
}

// ---------------------------------------------------------------------------
// Trade list
// ---------------------------------------------------------------------------

function formatNumber(n) {
    return n.toLocaleString("en-US", { maximumFractionDigits: 8 });
}

async function renderTrades() {
    const list = document.getElementById("trade-list");
    let trades;
    try {
        trades = await api.listTrades();
    } catch (e) {
        showError(`Could not load trades: ${e.message}`);
        return;
    }

    // Newest first
    trades.sort((a, b) => (b.date.localeCompare(a.date)) || (b.id - a.id));

    document.getElementById("empty-trades").hidden = trades.length > 0;
    list.innerHTML = "";

    for (const t of trades) {
        const isGold = t.assetType === "GOLD";
        const li = document.createElement("li");
        // textContent (not innerHTML) for user data -> no HTML injection
        const info = document.createElement("div");
        info.className = "info";
        info.innerHTML = `<span class="side-${t.side}"></span> <strong></strong>
                          <div class="meta"></div>`;
        info.querySelector("span").textContent = t.side;
        info.querySelector("strong").textContent = t.symbol;
        info.querySelector(".meta").textContent =
            `${secret(formatNumber(t.qty) + (isGold ? " g" : ""))} @ ${formatNumber(t.price)} ` +
            `${t.currency}${isGold ? "/oz" : ""} · ${t.date}` +
            (t.fee > 0 ? ` · fee ${secret(formatNumber(t.fee))}` : "");

        const del = document.createElement("button");
        del.type = "button";
        del.textContent = "Delete";
        del.addEventListener("click", async () => {
            if (!confirm(`Delete ${t.side} ${t.symbol} from ${t.date}?`)) return;
            try {
                await api.deleteTrade(t.id);
                await refreshAll();
            } catch (e) {
                showError(e.message);
            }
        });

        li.append(info, del);
        list.appendChild(li);
    }
}

// ---------------------------------------------------------------------------
// Portfolio view (GET /api/portfolio)
// ---------------------------------------------------------------------------
//
// Response (computed by the C++ code):
//   { ok, usdPerEur,
//     totals: { investedEur, valueEur, realisedPnlEur, realisedCostEur, unrealisedPnlEur },
//     positions: [ { id, symbol, name, assetType, currency, open, hasPrice,
//                    quantity, avgBuyPrice, currentPrice, invested, marketValue,
//                    unrealisedPnl, realisedPnl, realisedCost, realisedCostEur,
//                    investedEur, valueEur, unrealisedPnlEur, realisedPnlEur }, ... ] }
// Gold: quantity in grams, prices per troy ounce.

function formatMoney(amount, currency) {
    return amount.toLocaleString("en-US", { style: "currency", currency });
}

// "+€12.34" / "-€12.34", with a color class.
function formatPnl(amount, currency) {
    const sign = amount > 0.005 ? "+" : amount < -0.005 ? "-" : "";
    return sign + formatMoney(Math.abs(amount), currency);
}

function pnlClass(amount) {
    return amount > 0.005 ? "positive" : amount < -0.005 ? "negative" : "";
}

function formatPercent(part, whole) {
    if (!(whole > 0)) return "";
    const pct = (part / whole) * 100;
    return ` (${pct >= 0 ? "+" : ""}${pct.toFixed(2)}%)`;
}

// Privacy: the "Hide" button masks everything that reveals how much money is
// in the portfolio (values, invested, PnL amounts, quantities, fees) - in the
// portfolio card and in the trade history. Percentages and prices stay visible.
// The choice is remembered in the browser.
// Hide/Show is a board setting (GET/PUT /api/settings), so the board's display
// hides the amounts too. The browser keeps a copy only so the page starts in
// the last known state, before the board has answered.
const HIDE_KEY = "hideAmounts";
let amountsHidden = localStorage.getItem(HIDE_KEY) === "1";

function secret(text) {
    return amountsHidden ? "****" : text;
}

function setPnl(el, amount, base) {
    el.textContent = secret(formatPnl(amount, "EUR")) + formatPercent(amount, base);
    el.className = "value " + pnlClass(amount);
}

// Builds a "left ... right" line; right side may carry a PnL color.
function line(left, right = "", rightClass = "") {
    const div = document.createElement("div");
    div.className = "line";
    div.innerHTML = "<span></span><span></span>";
    div.children[0].textContent = left;
    div.children[1].textContent = right;
    div.children[1].className = rightClass;
    return div;
}

// A position is shown in the currency it was bought in (p.currency): value,
// prices, PnL and realised. Only the totals at the top are in EUR.
function renderPosition(p) {
    const li = document.createElement("li");
    const isGold = p.assetType === "GOLD";
    const unit = isGold ? "/oz" : "";
    const qty = secret(`${formatNumber(p.quantity)}${isGold ? " g" : ""}`);
    const cur = p.currency;

    // Realised result of the sales, with % of what the sold lots cost.
    const realised = () => line(
        "Realised",
        secret(formatPnl(p.realisedPnl, cur)) + formatPercent(p.realisedPnl, p.realisedCost),
        pnlClass(p.realisedPnl));

    if (!p.open) {
        // Closed: only the realised result matters.
        li.append(line(`${p.symbol}  ${p.name || ""}`), realised());
        return li;
    }

    const head = line(`${p.symbol}  ${p.name || ""}`, secret(formatMoney(p.marketValue, cur)));
    head.children[0].style.fontWeight = "600";
    head.children[1].style.fontWeight = "600";

    const price = p.hasPrice ? formatMoney(p.currentPrice, cur) + unit : "n/a";
    const details = line(
        `${qty} · avg ${formatMoney(p.avgBuyPrice, cur)}${unit} → ${price}`,
        secret(formatPnl(p.unrealisedPnl, cur)) + formatPercent(p.unrealisedPnl, p.invested),
        pnlClass(p.unrealisedPnl));
    details.children[0].className = "muted";

    li.append(head, details);

    // Non-EUR positions: the EUR equivalent (what counts in the totals),
    // which also includes the effect of the exchange rate.
    if (cur !== "EUR" && p.hasPrice) {
        const eur = line("",
            `${secret(formatMoney(p.valueEur, "EUR"))} · ` +
            `${secret(formatPnl(p.unrealisedPnlEur, "EUR"))} in EUR`);
        eur.children[1].className = "muted";
        li.append(eur);
    }
    if (Math.abs(p.realisedPnl) > 0.005) {
        const r = realised();
        r.children[0].className = "muted";
        li.append(r);
    }
    if (!p.hasPrice) {
        const w = line("⚠️ No price right now - valued at cost");
        w.children[0].className = "warn";
        li.append(w);
    }
    return li;
}

// The last answer from the server, so "Hide"/"Show" can redraw without a new request.
let lastPortfolio = null;
let lastPortfolioTime = "";

async function renderPortfolio() {
    const status = document.getElementById("portfolio-status");

    status.textContent = "Asking the market… ⏳";
    let data;
    try {
        data = await api.getPortfolio();
        if (!data.ok) throw new Error(data.error);
    } catch (e) {
        status.textContent = e.message;
        document.getElementById("totals").hidden = true;
        document.getElementById("positions").innerHTML = "";
        document.getElementById("closed-section").hidden = true;
        lastPortfolio = null;
        return;
    }
    lastPortfolio = data;
    lastPortfolioTime = new Date().toLocaleTimeString();
    drawPortfolio(data);
}

function drawPortfolio(data) {
    const status = document.getElementById("portfolio-status");
    const totalsEl = document.getElementById("totals");
    const openList = document.getElementById("positions");
    const closedList = document.getElementById("closed-positions");
    const closedSection = document.getElementById("closed-section");

    const t = data.totals;
    document.getElementById("total-value").textContent = secret(formatMoney(t.valueEur, "EUR"));
    document.getElementById("total-invested").textContent =
        secret(formatMoney(t.investedEur, "EUR"));
    setPnl(document.getElementById("total-unrealised"), t.unrealisedPnlEur, t.investedEur);
    // Realised % = of what the sold lots cost (FIFO), not of the current investment.
    setPnl(document.getElementById("total-realised"), t.realisedPnlEur, t.realisedCostEur);
    totalsEl.hidden = data.positions.length === 0;

    // Biggest positions first.
    const open = data.positions.filter((p) => p.open).sort((a, b) => b.valueEur - a.valueEur);
    const closed = data.positions.filter((p) => !p.open);

    openList.innerHTML = "";
    open.forEach((p) => openList.appendChild(renderPosition(p)));
    closedList.innerHTML = "";
    closed.forEach((p) => closedList.appendChild(renderPosition(p)));
    closedSection.hidden = closed.length === 0;

    status.textContent = data.positions.length === 0
        ? "Nothing here yet - add your first trade above 👆"
        : `EUR/USD ${data.usdPerEur.toFixed(4)} · updated ${lastPortfolioTime}`;
}

function updateHideButton() {
    const button = document.getElementById("toggle-amounts");
    button.textContent = amountsHidden ? "👁 Show portfolio" : "🙈 Hide portfolio";
    button.classList.toggle("on", amountsHidden);  // filled while the amounts are hidden
    button.setAttribute("aria-pressed", String(amountsHidden));
}

function setAmountsHidden(hidden) {
    amountsHidden = hidden;
    localStorage.setItem(HIDE_KEY, hidden ? "1" : "0");
    updateHideButton();
    if (lastPortfolio) drawPortfolio(lastPortfolio);
    renderTrades();  // the trade history masks quantities and fees too
}

async function toggleAmounts() {
    const wanted = !amountsHidden;
    setAmountsHidden(wanted);  // the page reacts at once...
    try {
        await api.saveSettings({ hideAmounts: wanted });  // ...and the board's display too
    } catch (e) {
        setAmountsHidden(!wanted);  // the board didn't take it: show the real state
        alert(`Could not change Hide on the board: ${e.message}`);
    }
}

// The board's setting wins over the browser's copy (it may have been changed
// from another phone).
async function loadSettings() {
    try {
        const settings = await api.getSettings();
        if (settings.hideAmounts !== amountsHidden) setAmountsHidden(settings.hideAmounts);
    } catch (e) {
        // Keep the browser's copy; the page still works.
    }
}

// Trades changed -> both lists need to be redrawn.
async function refreshAll() {
    await Promise.all([renderTrades(), renderPortfolio()]);
}

// ---------------------------------------------------------------------------
// Backup: export / import of all trades
// ---------------------------------------------------------------------------

// Downloads the trades as a JSON file (the same format as trades.json).
async function exportTrades() {
    try {
        const trades = await api.listTrades();
        const blob = new Blob([JSON.stringify(trades, null, 2)], { type: "application/json" });
        const link = document.createElement("a");
        link.href = URL.createObjectURL(blob);
        link.download = `portfolio-trades-${today()}.json`;
        link.click();
        URL.revokeObjectURL(link.href);
        setBackupStatus(`Exported ${trades.length} trade(s).`);
    } catch (e) {
        setBackupStatus(`Export failed: ${e.message}`, true);
    }
}

// Replaces ALL trades with the ones from a backup file - after a confirmation.
async function importTrades(file) {
    let trades;
    try {
        trades = JSON.parse(await file.text());
    } catch (e) {
        setBackupStatus("That file is not valid JSON.", true);
        return;
    }
    if (!Array.isArray(trades)) {
        setBackupStatus("That file is not a list of trades.", true);
        return;
    }
    if (!confirm(`Replace ALL current trades with the ${trades.length} trade(s) ` +
                 `from "${file.name}"? Export first if you want to keep the current ones.`)) {
        return;
    }
    try {
        const result = await api.importTrades(trades);
        setBackupStatus(`Imported ${result.imported} trade(s).`);
        await refreshAll();
    } catch (e) {
        setBackupStatus(e.message, true);  // nothing was changed
    }
}

function setBackupStatus(text, isError = false) {
    const el = document.getElementById("backup-status");
    el.textContent = text;
    el.className = isError ? "error" : "muted";
    el.hidden = false;
}

// ---------------------------------------------------------------------------
// Start-up
// ---------------------------------------------------------------------------

document.getElementById("mode-badge").textContent = USE_MOCK ? "MOCK DATA" : "ESP32";
document.getElementById("date").value = today();
document.getElementById("date").max = today();
assetTypeEl.addEventListener("change", onAssetTypeChange);
currencyEl.addEventListener("change", updateFeeUnit);
symbolEl.addEventListener("input", onSymbolInput);
symbolEl.addEventListener("blur", hideSuggestions);
form.addEventListener("submit", onSubmit);
onAssetTypeChange();
document.getElementById("refresh").addEventListener("click", renderPortfolio);
document.getElementById("toggle-amounts").addEventListener("click", toggleAmounts);
document.getElementById("export").addEventListener("click", exportTrades);
const importFileEl = document.getElementById("import-file");
document.getElementById("import").addEventListener("click", () => importFileEl.click());
importFileEl.addEventListener("change", () => {
    if (importFileEl.files.length) importTrades(importFileEl.files[0]);
    importFileEl.value = "";  // picking the same file again fires "change" again
});
updateHideButton();
loadSettings();
refreshAll();
