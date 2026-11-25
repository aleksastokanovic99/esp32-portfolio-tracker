// Iteration 1: WiFi + live BTC price (CoinGecko).
//
// main.cpp only wires the modules together and schedules the work:
//   WifiConnection  - joins the home network
//   HttpFetch       - downloads JSON over HTTPS
//   PriceParsers    - extracts the price (lib/prices, unit-tested on the PC)
//   Screen          - draws on the display
//
// loop() never waits with delay(): it runs thousands of times per second and
// only checks "is it time to do X?" using millis(). That keeps the board
// responsive (touch and the web server will be added to the same loop later).

#include <Arduino.h>

#include <cstring>
#include <ctime>

#include "HttpFetch.h"
#include "MarketHours.h"
#include "PriceParsers.h"
#include "Screen.h"
#include "TimeSync.h"
#include "WifiConnection.h"
#include "secrets.h"

static const char* kBtcUrl =
    "https://api.coingecko.com/api/v3/simple/price?ids=bitcoin&vs_currencies=eur,usd";

static const uint32_t kRefreshMs = 60 * 1000;      // normal refresh
static const uint32_t kRetryMs = 15 * 1000;        // after a failed fetch
static const uint32_t kStatusTickMs = 1000;        // "updated Xs ago" counter
static const uint32_t kWifiHintAfterMs = 20 * 1000;
static const uint32_t kTimeLogMs = 60 * 1000;          // step 1: time check on Serial

static bool fetchedOnce = false;     // has any fetch been attempted yet?
static uint32_t lastFetchAt = 0;     // millis() of the last attempt
static uint32_t nextFetchDelay = 0;  // kRefreshMs or kRetryMs
static bool hasPrice = false;
static uint32_t lastSuccessAt = 0;
static String lastError;             // "" = last fetch succeeded
static uint32_t lastStatusTick = 0;
static bool wasConnected = false;
static bool wifiHintShown = false;
static uint32_t lastTimeLog = 0;
static bool timeLoggedOnce = false;

// Template values from secrets.example.h mean "no key".
static bool hasCoinGeckoKey() {
    return std::strncmp(COINGECKO_API_KEY, "your-", 5) != 0;
}

static void fetchBtcPrice() {
    String body, error;
    const char* header = hasCoinGeckoKey() ? "x-cg-demo-api-key" : nullptr;
    const char* key = hasCoinGeckoKey() ? COINGECKO_API_KEY : nullptr;

    double eur = 0.0, usd = 0.0;
    if (!httpsGet(kBtcUrl, body, error, header, key)) {
        lastError = error;
    } else if (!parseCoinGeckoPrice(body.c_str(), "bitcoin", "eur", eur) ||
               !parseCoinGeckoPrice(body.c_str(), "bitcoin", "usd", usd)) {
        lastError = "unexpected response";
    } else {
        lastError = "";
        hasPrice = true;
        lastSuccessAt = millis();
        screen::showBtcPrice(eur, usd);
        Serial.printf("BTC: %.0f EUR / %.0f USD\n", eur, usd);
    }
    if (!lastError.isEmpty()) {
        Serial.println("BTC fetch failed: " + lastError);
    }
    nextFetchDelay = lastError.isEmpty() ? kRefreshMs : kRetryMs;
}

// Bottom line: either the last error, or IP + how old the price is.
static void drawStatus() {
    if (!lastError.isEmpty()) {
        screen::showStatus("Error: " + lastError + " - retrying", screen::Status::ERROR);
    } else if (hasPrice) {
        uint32_t ageS = (millis() - lastSuccessAt) / 1000;
        screen::showStatus(wifi::ipAddress() + "  |  updated " + String(ageS) + "s ago",
                           screen::Status::OK);
    }
}

// Step 1 check: prints UTC time and the state of both exchanges, e.g.
// "UTC 2026-11-25 14:32 | New York UTC-5 | US market open | XETRA open"
static void logTimeAndMarkets() {
    int64_t utc = timesync::nowUtc();
    time_t t = static_cast<time_t>(utc);
    struct tm parts;
    gmtime_r(&t, &parts);  // split Unix time into year/month/day... (UTC)
    char text[24];
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &parts);
    Serial.printf("UTC %s | New York UTC%+d | US market %s | XETRA %s\n", text,
                  newYorkUtcOffset(utc) / 3600, isUsMarketOpen(utc) ? "open" : "closed",
                  isXetraOpen(utc) ? "open" : "closed");
}

void setup() {
    Serial.begin(115200);
    Serial.println("Portfolio Tracker - boot");

    screen::begin();
    screen::showStatus("Connecting to WiFi...");
    wifi::begin();
    timesync::begin();
}

void loop() {
    uint32_t now = millis();

    // --- WiFi state ---
    bool connected = wifi::isConnected();
    if (connected != wasConnected) {  // react only when the state changes
        wasConnected = connected;
        if (connected) {
            Serial.println("WiFi connected, IP " + wifi::ipAddress());
            screen::showStatus("WiFi OK: " + wifi::ipAddress(), screen::Status::OK);
        } else {
            Serial.println("WiFi disconnected");
            screen::showStatus("Connecting to WiFi...");
        }
    }
    if (!connected) {
        if (now > kWifiHintAfterMs && !fetchedOnce && !wifiHintShown) {
            // Still nothing after 20 s: most likely wrong credentials or a 5 GHz network.
            // Drawn once - loop() runs thousands of times per second.
            wifiHintShown = true;
            screen::showStatus("No WiFi - check secrets.h (2.4 GHz only)", screen::Status::ERROR);
        }
        return;  // nothing else to do without a network
    }

    // --- Time (step 1 check): first log right after sync, then once a minute ---
    if (timesync::isSynced() && (!timeLoggedOnce || now - lastTimeLog >= kTimeLogMs)) {
        timeLoggedOnce = true;
        lastTimeLog = now;
        logTimeAndMarkets();
    }

    // --- Price refresh ---
    // `now - lastFetchAt` stays correct even when millis() wraps around (~49 days).
    if (!fetchedOnce || now - lastFetchAt >= nextFetchDelay) {
        fetchedOnce = true;
        lastFetchAt = now;
        fetchBtcPrice();
        drawStatus();
    }

    // --- Status line, once per second ---
    if (now - lastStatusTick >= kStatusTickMs) {
        lastStatusTick = now;
        drawStatus();
    }
}
