// Portfolio Tracker firmware.
//
// main.cpp only wires the modules together:
//   WifiConnection  - joins the home network
//   TimeSync        - current UTC time (NTP)
//   TradeStore      - trades in the flash file system (LittleFS)
//   Prices          - which prices to fetch, from where and when
//   lib/portfolio   - portfolio logic: FIFO, PnL, EUR (unit-tested on the PC)
//   lib/display     - text of the position pages (unit-tested on the PC)
//   Touch           - taps on the screen (tap = next page)
//   Screen          - draws the pages on the display
//   WebUi           - web server for the phone (page + REST API, portfolio.local)
//   lib/api         - JSON of the API responses (unit-tested on the PC)
//
// loop() never waits with delay(): it runs thousands of times per second and
// only checks "is there something to do?". That keeps the board responsive
// (taps are noticed quickly, the web server answers the phone).

#include <Arduino.h>

#include <algorithm>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "ApiJson.h"
#include "Ledger.h"
#include "MarketHours.h"
#include "NumberFormat.h"
#include "PositionList.h"
#include "Prices.h"
#include "Screen.h"
#include "Search.h"
#include "TimeSync.h"
#include "Touch.h"
#include "TradeJson.h"
#include "TradeStore.h"
#include "Valuation.h"
#include "WebUi.h"
#include "WifiConnection.h"

// ---------------------------------------------------------------------------
// Trades and portfolio
// ---------------------------------------------------------------------------

static std::vector<Trade> trades;                // what /trades.json holds
static Portfolio basePortfolio;                  // trades replayed, no prices yet
static std::map<std::string, AssetInfo> assets;  // priceId -> symbol, name, type
static String tradesError;                       // "" = trades loaded fine
static Settings settings;                        // from /settings.json (phone)
static std::vector<std::string> missingPrices;   // symbols of open positions without a price

// Replays `trades` (same lib/portfolio code as the PC tests and portfolio_cli)
// and tells the Prices module which positions need a price. Called at boot
// and after every add/delete/import from the phone.
static void replayTrades() {
    tradesError = "";  // an import can replace a trades.json the board couldn't read
    basePortfolio = Portfolio();
    std::string error;
    if (!buildPortfolio(trades, basePortfolio, error)) {
        tradesError = String("trades: ") + error.c_str();
        Serial.println(tradesError);
        return;
    }
    assets = assetInfoFromTrades(trades);

    // Group the open positions by price source (same rules as the dev server).
    prices::Holdings holdings;
    for (const Position& p : basePortfolio.positions()) {
        if (p.quantity() <= 0.0) continue;  // closed: only realised PnL, no price needed
        AssetType type = assets[p.id()].assetType;
        if (type == AssetType::CRYPTO) {
            holdings.cryptoIds.push_back(p.id());
            holdings.cryptoCurrency[p.id()] = p.currency();
        } else if (type == AssetType::STOCK) {
            bool european = p.id().find('.') != std::string::npos;  // VWCE.DE
            (european ? holdings.euSymbols : holdings.usSymbols).push_back(p.id());
        }
        // GOLD: the gold price is always fetched (it is also a market row).
    }
    prices::setHoldings(holdings);
    Serial.printf("Trades: %u, %u position(s)\n", (unsigned)trades.size(),
                  (unsigned)basePortfolio.positions().size());
}

// Mounts the file system and reads /settings.json and /trades.json.
static void loadTrades() {
    if (!tradestore::begin(tradesError)) {
        Serial.println("Trades: " + tradesError);
        return;
    }
    settings = tradestore::loadSettings();
    if (!tradestore::load(trades, tradesError)) {
        Serial.println("Trades: " + tradesError);
        return;
    }
    replayTrades();
}

// Latest results, computed after every new price and drawn on the current page.
static bool hasTotals = false;
static screen::Totals totals;
static std::vector<PositionLine> positionLines;  // open positions, best % first
static Portfolio pricedPortfolio;                // with current prices (for the web API)

// Applies the latest prices to a copy of the portfolio and computes the
// totals (EUR) and the position lines (each in its own currency).
static void computePortfolio() {
    if (!tradesError.isEmpty() || prices::usdPerEur() <= 0.0) {
        return;  // totals in EUR need today's EUR/USD rate
    }
    Portfolio portfolio = basePortfolio;
    std::vector<std::string> missing =
        applyQuotes(portfolio, assets, prices::quotes(), prices::usdPerEur());

    missingPrices.clear();
    for (const std::string& id : missing) missingPrices.push_back(assets[id].symbol);

    totals.investedEur = portfolio.totalInvestedEur();
    totals.valueEur = portfolio.totalValueEur();
    totals.unrealisedEur = portfolio.totalUnrealisedPnlEur();
    totals.unrealisedPercent =
        totals.investedEur > 0.0 ? totals.unrealisedEur / totals.investedEur * 100.0 : 0.0;
    totals.realisedEur = portfolio.totalRealisedPnlEur();
    // Realised % is measured against the cost of what was sold (FIFO lots).
    double soldCost = portfolio.totalRealisedCostEur();
    totals.hasRealisedPercent = soldCost > 0.0;
    totals.realisedPercent = totals.hasRealisedPercent ? totals.realisedEur / soldCost * 100.0 : 0.0;
    hasTotals = true;

    totals.hideAmounts = settings.hideAmounts;
    positionLines = buildPositionLines(portfolio, assets, settings.hideAmounts);
    pricedPortfolio = portfolio;
}

static void showMarket() {
    if (prices::btcUsd() > 0) {
        screen::showMarketValue(screen::MarketRow::BTC,
                                String("$") + formatNumber(prices::btcUsd(), 0).c_str());
    }
    if (prices::goldUsd() > 0) {
        screen::showMarketValue(screen::MarketRow::GOLD,
                                String("$") + formatNumber(prices::goldUsd(), 0).c_str());
    }
    if (prices::spyUsd() > 0) {
        screen::showMarketValue(screen::MarketRow::SPY,
                                String("$") + formatNumber(prices::spyUsd(), 0).c_str());
    }
}

// ---------------------------------------------------------------------------
// Pages: 0 = overview, 1..n = positions (4 per page). A tap shows the next
// page; after the last one it wraps around to the overview.
// ---------------------------------------------------------------------------

static int currentPage = 0;

static int positionsPageCount() {
    const int perPage = screen::kPositionsPerPage;
    return (static_cast<int>(positionLines.size()) + perPage - 1) / perPage;
}

static int pageCount() {
    return 1 + positionsPageCount();
}

// Draws the current page with the latest data. Values that didn't change
// are not repainted (Screen remembers what it shows).
static void drawCurrentPage() {
    if (currentPage == 0) {
        showMarket();
        if (hasTotals) screen::showTotals(totals);
        return;
    }
    const int perPage = screen::kPositionsPerPage;
    int first = (currentPage - 1) * perPage;
    int last = std::min(first + perPage, static_cast<int>(positionLines.size()));
    std::vector<PositionLine> onPage(positionLines.begin() + first, positionLines.begin() + last);
    screen::showPositionsPage(currentPage - 1, positionsPageCount(), onPage);
}

static void nextPage() {
    currentPage = (currentPage + 1) % pageCount();
    if (currentPage == 0) screen::showOverviewPage();  // static labels first
    drawCurrentPage();
}

// ---------------------------------------------------------------------------
// Bottom message line - drawn only when its text changes.
// ---------------------------------------------------------------------------

static String shownMessage;

// Where the phone opens the web UI, e.g. "portfolio.local  |  192.168.1.47".
static String webAddress() {
    return String(webui::kHostName) + ".local  |  " + wifi::ipAddress();
}

static void setMessage(const String& text, screen::Message kind) {
    if (text == shownMessage) return;
    shownMessage = text;
    if (text.isEmpty()) {
        screen::clearMessage();
    } else {
        screen::showMessage(text, kind);
    }
}

// Shows the most important problem - trades > failing price source >
// positions without a price - or the WiFi address when all is fine.
static void showProblems() {
    if (!tradesError.isEmpty()) {
        setMessage(tradesError, screen::Message::ERROR);
        return;
    }
    String feedError = prices::firstError();
    if (!feedError.isEmpty()) {
        setMessage(feedError, screen::Message::ERROR);
        return;
    }
    // Before every source ran once, a missing price just hasn't arrived yet.
    if (prices::allAttempted() && !missingPrices.empty()) {
        String text = "no price: ";
        for (size_t i = 0; i < missingPrices.size(); i++) {
            if (i > 0) text += ", ";
            text += missingPrices[i].c_str();
        }
        setMessage(text, screen::Message::ERROR);
        return;
    }
    // No problems: show where the phone can open the web UI.
    setMessage(webAddress(), screen::Message::INFO);
}

// Recomputes the portfolio with the latest prices and redraws the screen.
// After a new price, and after a trade was added or deleted.
static void refreshScreen() {
    computePortfolio();
    if (currentPage >= pageCount()) {  // a position disappeared -> fewer pages
        currentPage = 0;
        screen::showOverviewPage();
    }
    drawCurrentPage();
    showProblems();
}

// ---------------------------------------------------------------------------
// Web API (served by WebUi; the data lives here)
// ---------------------------------------------------------------------------

static String apiTrades() {
    return tradestore::readRaw();
}

// The same JSON the dev server returns (lib/api), with the prices the board
// already has - no extra API calls.
static String apiPortfolio() {
    if (!tradesError.isEmpty()) {
        return errorJson(tradesError.c_str()).c_str();
    }
    if (!hasTotals) {
        return errorJson("Prices are still loading - try again in a few seconds.").c_str();
    }
    return portfolioToJson(pricedPortfolio, assets, prices::usdPerEur()).c_str();
}

// Today's date in UTC as "YYYY-MM-DD", or "" before the clock is synced.
static std::string todayUtc() {
    if (!timesync::isSynced()) return "";
    time_t t = static_cast<time_t>(timesync::nowUtc());
    struct tm parts;
    gmtime_r(&t, &parts);
    char text[11];
    strftime(text, sizeof(text), "%Y-%m-%d", &parts);
    return text;
}

// Saves the new trade list and makes it the current one: replays it,
// updates which prices are fetched and redraws the screen.
static bool commitTrades(const std::vector<Trade>& updated, String& error) {
    if (!tradestore::save(updated, error)) return false;
    trades = updated;
    replayTrades();
    refreshScreen();
    return true;
}

// Never trust data from a client: the board checks everything itself, with
// the same lib/portfolio rules as the dev server (e.g. no overselling).
static webui::Reply apiAddTrade(const String& json) {
    if (!tradesError.isEmpty()) {
        // Writing now would overwrite a trades.json the board couldn't read.
        return {409, "The board couldn't load its trades (" + tradesError + ") - fix that first."};
    }
    Trade trade;
    std::string error;
    if (!parseNewTrade(json.c_str(), trade, error)) {
        return {400, error.c_str()};
    }
    std::string today = todayUtc();
    if (!today.empty() && trade.date > today) {
        return {400, "date is in the future"};
    }
    // USD trades need the EUR/USD rate of their date (for the EUR totals).
    if (trade.currency == Currency::USD) {
        String fxError;
        if (!prices::usdPerEurOn(trade.date, trade.usdPerEur, fxError)) {
            return {502, String("Could not get the EUR/USD rate for ") + trade.date.c_str() +
                             ": " + fxError};
        }
    }
    trade.id = nextTradeId(trades);

    // Would the portfolio still be valid with this trade? (e.g. no overselling)
    if (!canAddTrade(trades, trade, error)) {
        return {400, error.c_str()};
    }
    std::vector<Trade> updated = trades;
    updated.push_back(trade);
    String saveError;
    if (!commitTrades(updated, saveError)) {
        return {500, "Could not save: " + saveError};
    }
    Serial.printf("Trade #%d added: %s\n", trade.id, trade.symbol.c_str());
    return {201, tradeToJson(trade).c_str()};
}

// The phone searches while typing (with a short pause), so this runs often.
static webui::Reply apiSearch(const String& type, const String& query) {
    // Gold has one fixed "symbol" (XAU), the form doesn't search for it.
    if (query.length() < 2 || (type != "STOCK" && type != "CRYPTO")) {
        return {200, "[]"};
    }
    if (query.length() > 40) {
        return {400, "search text too long"};
    }
    std::vector<SymbolMatch> matches;
    String error;
    if (!search::find(type, query, matches, error)) {
        Serial.println("  search failed: " + error);
        return {502, "search failed: " + error};
    }
    Serial.printf("  %u match(es)\n", (unsigned)matches.size());
    return {200, symbolMatchesToJson(matches).c_str()};
}

// Restores a backup: replaces ALL trades, but only if the whole file is
// valid. Allowed even when trades.json couldn't be read - that's how to fix it.
static webui::Reply apiImportTrades(const String& json) {
    std::vector<Trade> imported;
    std::string error;
    if (!parseImport(json.c_str(), imported, error)) {
        return {400, String("Backup not imported: ") + error.c_str()};
    }
    String saveError;
    if (!commitTrades(imported, saveError)) {
        return {500, "Could not save: " + saveError};
    }
    Serial.printf("Trades imported: %u\n", (unsigned)imported.size());
    return {200, String("{\"imported\":") + imported.size() + "}"};
}

static String apiSettings() {
    return settingsToJson(settings).c_str();
}

// E.g. the "Hide" button on the phone: {"hideAmounts":true}. The display
// follows right away.
static webui::Reply apiSaveSettings(const String& json) {
    Settings updated = settings;
    std::string error;
    if (!parseSettings(json.c_str(), updated, error)) {
        return {400, error.c_str()};
    }
    String saveError;
    if (!tradestore::saveSettings(updated, saveError)) {
        return {500, "Could not save: " + saveError};
    }
    settings = updated;
    Serial.printf("Settings: hideAmounts=%s\n", settings.hideAmounts ? "true" : "false");
    refreshScreen();
    return {200, settingsToJson(settings).c_str()};
}

static webui::Reply apiDeleteTrade(int id) {
    if (!tradesError.isEmpty()) {
        return {409, "The board couldn't load its trades (" + tradesError + ") - fix that first."};
    }
    std::string error;
    // Would the portfolio still be valid without it? (a later sell may need this buy)
    if (!canDeleteTrade(trades, id, error)) {
        int status = error == "trade not found" ? 404 : 400;
        return {status, error.c_str()};
    }
    std::vector<Trade> updated;
    for (const Trade& t : trades) {
        if (t.id != id) updated.push_back(t);
    }
    String saveError;
    if (!commitTrades(updated, saveError)) {
        return {500, "Could not save: " + saveError};
    }
    Serial.printf("Trade #%d deleted\n", id);
    return {204, ""};
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------

static const uint32_t kWifiHintAfterMs = 20 * 1000;
static bool wasConnected = false;
static bool wifiHintShown = false;
static bool timeLogged = false;

// One line on Serial after the first time sync, e.g.
// "Time synced: UTC 2026-11-25 14:32 | US market open | XETRA open"
static void logTime() {
    int64_t utc = timesync::nowUtc();
    time_t t = static_cast<time_t>(utc);
    struct tm parts;
    gmtime_r(&t, &parts);
    char text[24];
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &parts);
    Serial.printf("Time synced: UTC %s | US market %s | XETRA %s\n", text,
                  isUsMarketOpen(utc) ? "open" : "closed", isXetraOpen(utc) ? "open" : "closed");
}

void setup() {
    Serial.begin(115200);
    Serial.println("Portfolio Tracker - boot");

    screen::begin();
    touch::begin();
    loadTrades();
    if (!tradesError.isEmpty()) {
        setMessage(tradesError, screen::Message::ERROR);
    } else {
        setMessage("Connecting to WiFi...", screen::Message::INFO);
    }
    wifi::begin();
    timesync::begin();
    webui::begin({apiTrades, apiPortfolio, apiAddTrade, apiDeleteTrade, apiSearch,
                  apiImportTrades, apiSettings, apiSaveSettings});
}

void loop() {
    uint32_t now = millis();

    // --- Touch: works with or without WiFi ---
    if (touch::tapped(now)) {
        nextPage();
    }

    // --- Web server: answer the phone ---
    webui::handle();

    // --- WiFi state: react only when it changes ---
    bool connected = wifi::isConnected();
    if (connected != wasConnected) {
        wasConnected = connected;
        if (connected) {
            Serial.println("WiFi connected, IP " + wifi::ipAddress());
            webui::onWifiConnected();  // portfolio.local
            if (tradesError.isEmpty()) {
                setMessage(webAddress(), screen::Message::INFO);
            }
        } else {
            Serial.println("WiFi disconnected");
            setMessage("WiFi lost - reconnecting...", screen::Message::ERROR);
        }
    }
    if (!connected) {
        if (now > kWifiHintAfterMs && !wifiHintShown && !prices::allAttempted()) {
            // Still nothing after 20 s: most likely wrong credentials or a 5 GHz network.
            wifiHintShown = true;
            setMessage("No WiFi - check secrets.h (2.4 GHz only)", screen::Message::ERROR);
        }
        return;  // nothing else to do without a network
    }

    if (!timeLogged && timesync::isSynced()) {
        timeLogged = true;
        logTime();
    }

    // --- Prices: at most one source per pass; recompute and redraw after each ---
    if (prices::update(now)) {
        refreshScreen();
    }
}
