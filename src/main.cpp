// Portfolio Tracker firmware.
//
// main.cpp only wires the modules together:
//   WifiConnection  - joins the home network
//   TimeSync        - current UTC time (NTP)
//   TradeStore      - trades in the flash file system (LittleFS)
//   Prices          - which prices to fetch, from where and when
//   lib/portfolio   - portfolio logic: FIFO, PnL, EUR (unit-tested on the PC)
//   Screen          - draws on the display
//
// loop() never waits with delay(): it runs thousands of times per second and
// only checks "is there something to do?". That keeps the board responsive
// (touch and the web server will be added to the same loop later).

#include <Arduino.h>

#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "Ledger.h"
#include "MarketHours.h"
#include "NumberFormat.h"
#include "Prices.h"
#include "Screen.h"
#include "TimeSync.h"
#include "TradeStore.h"
#include "Valuation.h"
#include "WifiConnection.h"

// ---------------------------------------------------------------------------
// Trades and portfolio
// ---------------------------------------------------------------------------

static Portfolio basePortfolio;                  // trades replayed, no prices yet
static std::map<std::string, AssetInfo> assets;  // priceId -> symbol, name, type
static String tradesError;                       // "" = trades loaded fine
static std::vector<std::string> missingPrices;   // symbols of open positions without a price

// Loads /trades.json, replays it (same lib/portfolio code as the PC tests and
// portfolio_cli) and tells the Prices module which positions need a price.
static void loadTrades() {
    std::vector<Trade> trades;
    if (!tradestore::begin(tradesError) || !tradestore::load(trades, tradesError)) {
        Serial.println("Trades: " + tradesError);
        return;
    }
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
    Serial.printf("Trades: %u loaded, %u position(s)\n", (unsigned)trades.size(),
                  (unsigned)basePortfolio.positions().size());
}

// Applies the latest prices to a copy of the portfolio and shows the totals.
static void showPortfolio() {
    if (!tradesError.isEmpty() || prices::usdPerEur() <= 0.0) {
        return;  // totals in EUR need today's EUR/USD rate
    }
    Portfolio portfolio = basePortfolio;
    std::vector<std::string> missing =
        applyQuotes(portfolio, assets, prices::quotes(), prices::usdPerEur());

    missingPrices.clear();
    for (const std::string& id : missing) missingPrices.push_back(assets[id].symbol);

    screen::Totals t;
    t.investedEur = portfolio.totalInvestedEur();
    t.valueEur = portfolio.totalValueEur();
    t.unrealisedEur = portfolio.totalUnrealisedPnlEur();
    t.unrealisedPercent = t.investedEur > 0.0 ? t.unrealisedEur / t.investedEur * 100.0 : 0.0;
    t.realisedEur = portfolio.totalRealisedPnlEur();
    // Realised % is measured against the cost of what was sold (FIFO lots).
    double soldCost = portfolio.totalRealisedCostEur();
    t.hasRealisedPercent = soldCost > 0.0;
    t.realisedPercent = t.hasRealisedPercent ? t.realisedEur / soldCost * 100.0 : 0.0;
    screen::showTotals(t);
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
// Bottom message line - drawn only when its text changes.
// ---------------------------------------------------------------------------

static String shownMessage;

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
    // No problems: show the address the web UI will be reachable at.
    setMessage("WiFi OK  " + wifi::ipAddress(), screen::Message::INFO);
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
    loadTrades();
    if (!tradesError.isEmpty()) {
        setMessage(tradesError, screen::Message::ERROR);
    } else {
        setMessage("Connecting to WiFi...", screen::Message::INFO);
    }
    wifi::begin();
    timesync::begin();
}

void loop() {
    uint32_t now = millis();

    // --- WiFi state: react only when it changes ---
    bool connected = wifi::isConnected();
    if (connected != wasConnected) {
        wasConnected = connected;
        if (connected) {
            Serial.println("WiFi connected, IP " + wifi::ipAddress());
            // Shown until the first price arrives (needed later to open the web UI).
            if (tradesError.isEmpty()) {
                setMessage("WiFi OK  " + wifi::ipAddress(), screen::Message::INFO);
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

    // --- Prices: at most one source per pass; redraw after each ---
    if (prices::update(now)) {
        showMarket();
        showPortfolio();
        showProblems();
    }
}
