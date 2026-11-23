// Portfolio Tracker - phone web UI.
// Plain JavaScript, no frameworks: the files will be served from ESP32 flash.
//
// REST API (implemented later by the ESP32):
//   GET    /api/trades                  -> [ trade, ... ]
//   POST   /api/trades                  body: trade without id -> saved trade (with id)
//   DELETE /api/trades/{id}             -> 204 No Content
//   GET    /api/search?type=STOCK&q=vw  -> [ { symbol, name, exchange, priceId }, ... ]
//
// Trade JSON:
//   { "id": 1, "side": "BUY", "assetType": "STOCK", "symbol": "VWCE.DE",
//     "name": "Vanguard FTSE All-World...", "priceId": "VWCE.DE",
//     "qty": 10, "price": 150.5, "currency": "EUR", "date": "2026-11-23" }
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
    // The ESP32 forwards the search to Yahoo / CoinGecko. The browser can't
    // call Yahoo directly because Yahoo doesn't allow cross-origin (CORS) requests.
    async searchSymbols(type, query) {
        const res = await fetch(`/api/search?type=${type}&q=${encodeURIComponent(query)}`);
        if (!res.ok) throw new Error(`Search failed (${res.status})`);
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

function onAssetTypeChange() {
    const cfg = ASSET_TYPES[assetTypeEl.value];
    document.getElementById("qty-unit").textContent = cfg.qtyUnit;
    document.getElementById("price-unit").textContent = cfg.priceUnit;
    currencyEl.value = cfg.currency;   // sensible default, user can still change it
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
    }
    hideSuggestions();
}

function renderSuggestions(items) {
    if (items.length === 0) {
        showSuggestionInfo("No matching symbol found.");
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
        showSuggestionInfo("Searching...");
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
        await renderTrades();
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
            `${formatNumber(t.qty)}${isGold ? " g" : ""} @ ${formatNumber(t.price)} ` +
            `${t.currency}${isGold ? "/oz" : ""} · ${t.date}`;

        const del = document.createElement("button");
        del.type = "button";
        del.textContent = "Delete";
        del.addEventListener("click", async () => {
            if (!confirm(`Delete ${t.side} ${t.symbol} from ${t.date}?`)) return;
            try {
                await api.deleteTrade(t.id);
                await renderTrades();
            } catch (e) {
                showError(e.message);
            }
        });

        li.append(info, del);
        list.appendChild(li);
    }
}

// ---------------------------------------------------------------------------
// Start-up
// ---------------------------------------------------------------------------

document.getElementById("mode-badge").textContent = USE_MOCK ? "MOCK DATA" : "ESP32";
document.getElementById("date").value = today();
document.getElementById("date").max = today();
assetTypeEl.addEventListener("change", onAssetTypeChange);
symbolEl.addEventListener("input", onSymbolInput);
symbolEl.addEventListener("blur", hideSuggestions);
form.addEventListener("submit", onSubmit);
onAssetTypeChange();
renderTrades();
