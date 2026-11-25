// Portfolio Tracker firmware.
//
// main.cpp only wires the modules together and schedules the work:
//   WifiConnection  - joins the home network
//   TimeSync        - current UTC time (NTP)
//   HttpFetch       - downloads JSON over HTTPS
//   lib/prices      - extracts prices from API responses (unit-tested on the PC)
//   lib/market      - exchange trading hours (unit-tested on the PC)
//   lib/format      - number formatting (unit-tested on the PC)
//   TradeStore      - trades in the flash file system (LittleFS)
//   lib/portfolio   - portfolio logic: FIFO, PnL, EUR (unit-tested on the PC)
//   Screen          - draws on the display
//
// loop() never waits with delay(): it runs thousands of times per second and
// only checks "is it time to do X?" using millis(). That keeps the board
// responsive (touch and the web server will be added to the same loop later).

#include <Arduino.h>

#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "HttpFetch.h"
#include "Ledger.h"
#include "MarketHours.h"
#include "NumberFormat.h"
#include "PriceParsers.h"
#include "Screen.h"
#include "TimeSync.h"
#include "TradeStore.h"
#include "WifiConnection.h"
#include "secrets.h"

// ---------------------------------------------------------------------------
// Price feeds: one per market row. Each knows how to fetch its price and
// how often. The scheduler in loop() runs at most ONE fetch per pass, because
// a single HTTPS request takes 0.5-2 s on the ESP32.
// ---------------------------------------------------------------------------

struct Feed {
    const char* name;
    screen::MarketRow row;
    uint32_t refreshMs;     // after a successful fetch
    uint32_t retryMs;       // after a failed fetch
    bool usMarketHours;     // refresh only while the US market is open
    bool (*fetch)(String& valueText, String& error);

    // State
    bool attempted = false;
    bool lastOk = false;
    uint32_t lastAttemptAt = 0;        // millis()
    bool lastAttemptWhileOpen = false; // was the US market open at the last attempt?
    String error;
};

// Template values from secrets.example.h mean "not configured".
static bool isConfigured(const char* secret) {
    return std::strncmp(secret, "your-", 5) != 0;
}

// Logs the start of a response we couldn't parse (API error messages are in
// there) and returns a short error for the screen.
static String unexpectedResponse(const String& body) {
    Serial.println("  unexpected response: " + body.substring(0, 200));
    return "unexpected response";
}

static String usd(double value, int decimals) {
    return String("$") + formatNumber(value, decimals).c_str();
}

static bool fetchBtc(String& text, String& error) {
    static const char* kUrl =
        "https://api.coingecko.com/api/v3/simple/price?ids=bitcoin&vs_currencies=usd";
    bool hasKey = isConfigured(COINGECKO_API_KEY);
    String body;
    if (!httpsGet(kUrl, body, error, hasKey ? "x-cg-demo-api-key" : nullptr,
                  hasKey ? COINGECKO_API_KEY : nullptr)) {
        return false;
    }
    double price = 0.0;
    if (!parseCoinGeckoPrice(body.c_str(), "bitcoin", "usd", price)) {
        error = unexpectedResponse(body);
        return false;
    }
    text = usd(price, 0);
    return true;
}

static bool fetchGold(String& text, String& error) {
    String body;
    if (!httpsGet("https://api.gold-api.com/price/XAU", body, error)) {
        return false;
    }
    double pricePerOunce = 0.0;
    if (!parseGoldApiPrice(body.c_str(), pricePerOunce)) {
        error = unexpectedResponse(body);
        return false;
    }
    text = usd(pricePerOunce, 2);
    return true;
}

static bool fetchSpy(String& text, String& error) {
    if (!isConfigured(TWELVE_DATA_API_KEY)) {
        error = "no Twelve Data key in secrets.h";
        return false;
    }
    String url = String("https://api.twelvedata.com/price?symbol=SPY&apikey=") +
                 TWELVE_DATA_API_KEY;
    String body;
    if (!httpsGet(url.c_str(), body, error)) {
        return false;
    }
    std::map<std::string, double> prices;
    if (parseTwelveDataPrices(body.c_str(), {"SPY"}, prices) != 1) {
        error = unexpectedResponse(body);  // e.g. {"code":429,"message":"...credits..."}
        return false;
    }
    text = usd(prices["SPY"], 2);
    return true;
}

static Feed feeds[] = {
    // name    row                       refresh         retry      US hours  fetch
    {"BTC",  screen::MarketRow::BTC,  60 * 1000,      30 * 1000, false,    fetchBtc},
    {"GOLD", screen::MarketRow::GOLD, 5 * 60 * 1000,  60 * 1000, false,    fetchGold},
    // Twelve Data costs credits (800/day): refresh only while the market is open.
    {"SPY",  screen::MarketRow::SPY,  5 * 60 * 1000,  60 * 1000, true,     fetchSpy},
};

static bool usMarketOpenNow() {
    return timesync::isSynced() && isUsMarketOpen(timesync::nowUtc());
}

static bool isDue(const Feed& f, uint32_t now) {
    if (!f.attempted) return true;  // first fetch right after boot, market open or not
    uint32_t wait = f.lastOk ? f.refreshMs : f.retryMs;
    // `now - lastAttemptAt` stays correct even when millis() wraps around (~49 days).
    if (now - f.lastAttemptAt < wait) return false;
    if (!f.usMarketHours || !f.lastOk) return true;
    // A closed market's price doesn't change. One more fetch right after the
    // close (last attempt was while open) catches the closing price.
    return usMarketOpenNow() || f.lastAttemptWhileOpen;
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

// ---------------------------------------------------------------------------
// Trades and portfolio
// ---------------------------------------------------------------------------

static std::vector<Trade> trades;
static String tradesError;  // "" = trades loaded fine

// Loads /trades.json from flash and rebuilds the portfolio from it, using the
// same lib/portfolio code as the PC tests and portfolio_cli.
static void loadTrades() {
    if (!tradestore::begin(tradesError) || !tradestore::load(trades, tradesError)) {
        Serial.println("Trades: " + tradesError);
        return;
    }
    Serial.printf("Trades: %u loaded from flash\n", (unsigned)trades.size());

    Portfolio portfolio;
    std::string error;
    if (!buildPortfolio(trades, portfolio, error)) {
        tradesError = String("trades: ") + error.c_str();
        Serial.println(tradesError);
        return;
    }
    // Step 3 check: positions without prices (prices come in step 4).
    for (const Position& p : portfolio.positions()) {
        Serial.printf("  %-10s qty %s  invested %s EUR  realised %s EUR\n", p.id().c_str(),
                      formatNumber(p.quantity(), 4).c_str(),
                      formatNumber(p.investedEur(), 2).c_str(),
                      formatSigned(p.realisedPnlEur(), 2).c_str());
    }
}

// Shows the most important problem (trades first, then the first failing
// feed), or clears the line when everything is fine.
static void showFeedErrors() {
    if (!tradesError.isEmpty()) {
        setMessage(tradesError, screen::Message::ERROR);
        return;
    }
    for (const Feed& f : feeds) {
        if (f.attempted && !f.lastOk) {
            setMessage(String(f.name) + ": " + f.error, screen::Message::ERROR);
            return;
        }
    }
    setMessage("", screen::Message::INFO);
}

static void runFeed(Feed& f, uint32_t now) {
    f.attempted = true;
    f.lastAttemptAt = now;
    f.lastAttemptWhileOpen = usMarketOpenNow();

    String text;
    f.lastOk = f.fetch(text, f.error);
    if (f.lastOk) {
        f.error = "";
        screen::showMarketValue(f.row, text);
        Serial.printf("%s: %s\n", f.name, text.c_str());
    } else {
        Serial.printf("%s failed: %s\n", f.name, f.error.c_str());
    }
    showFeedErrors();
}

// ---------------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------------

static const uint32_t kWifiHintAfterMs = 20 * 1000;
static bool wasConnected = false;
static bool wifiHintShown = false;
static bool timeLogged = false;

// One line on Serial after the first time sync, e.g.
// "Time synced: UTC 2026-11-25 14:32 | US market open"
static void logTime() {
    int64_t utc = timesync::nowUtc();
    time_t t = static_cast<time_t>(utc);
    struct tm parts;
    gmtime_r(&t, &parts);
    char text[24];
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &parts);
    Serial.printf("Time synced: UTC %s | US market %s\n", text,
                  isUsMarketOpen(utc) ? "open" : "closed");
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
            setMessage("WiFi OK  " + wifi::ipAddress(), screen::Message::INFO);
        } else {
            Serial.println("WiFi disconnected");
            setMessage("WiFi lost - reconnecting...", screen::Message::ERROR);
        }
    }
    if (!connected) {
        if (now > kWifiHintAfterMs && !wifiHintShown && !feeds[0].attempted) {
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

    // --- Prices: at most one fetch per pass ---
    for (Feed& f : feeds) {
        if (isDue(f, now)) {
            runFeed(f, now);
            break;
        }
    }
}
