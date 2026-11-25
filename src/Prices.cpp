#include "Prices.h"

#include <cstring>

#include "HttpFetch.h"
#include "MarketHours.h"
#include "PriceParsers.h"
#include "TimeSync.h"
#include "secrets.h"

namespace prices {

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

static Holdings holdings;
static std::map<std::string, Quote> quoteMap;
static double fxRate = 0.0;
static double btc = 0.0, gold = 0.0, spy = 0.0;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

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

static String join(const std::vector<std::string>& items) {
    String out;
    for (const std::string& item : items) {
        if (!out.isEmpty()) out += ',';
        out += item.c_str();
    }
    return out;
}

// ---------------------------------------------------------------------------
// Sources
// ---------------------------------------------------------------------------

static bool fetchFx(String& error) {
    String body;
    if (!httpsGet("https://api.frankfurter.dev/v1/latest?base=EUR&symbols=USD", body, error)) {
        return false;
    }
    double rate = 0.0;
    std::string date;
    if (!parseFrankfurterRate(body.c_str(), "USD", rate, date)) {
        error = unexpectedResponse(body);
        return false;
    }
    fxRate = rate;
    Serial.printf("EUR/USD: %.4f (%s)\n", rate, date.c_str());
    return true;
}

static bool fetchCrypto(String& error) {
    // BTC for the market row, plus every crypto position.
    std::vector<std::string> ids = {"bitcoin"};
    for (const std::string& id : holdings.cryptoIds) {
        if (id != "bitcoin") ids.push_back(id);
    }
    String url = "https://api.coingecko.com/api/v3/simple/price?ids=" + join(ids) +
                 "&vs_currencies=usd,eur";
    bool hasKey = isConfigured(COINGECKO_API_KEY);
    String body;
    if (!httpsGet(url.c_str(), body, error, hasKey ? "x-cg-demo-api-key" : nullptr,
                  hasKey ? COINGECKO_API_KEY : nullptr)) {
        return false;
    }
    if (!parseCoinGeckoPrice(body.c_str(), "bitcoin", "usd", btc)) {
        error = unexpectedResponse(body);
        return false;
    }
    // Each position in its own currency, so no conversion is needed.
    for (const std::string& id : holdings.cryptoIds) {
        Currency currency = holdings.cryptoCurrency[id];
        double price = 0.0;
        if (parseCoinGeckoPrice(body.c_str(), id.c_str(),
                                currency == Currency::EUR ? "eur" : "usd", price)) {
            quoteMap[id] = Quote{price, currency};
        }
    }
    Serial.printf("CoinGecko: BTC $%.0f, %u crypto position(s)\n", btc,
                  (unsigned)holdings.cryptoIds.size());
    return true;
}

static bool fetchGold(String& error) {
    String body;
    if (!httpsGet("https://api.gold-api.com/price/XAU", body, error)) {
        return false;
    }
    if (!parseGoldApiPrice(body.c_str(), gold)) {
        error = unexpectedResponse(body);
        return false;
    }
    quoteMap["XAU"] = Quote{gold, Currency::USD};  // per troy ounce
    Serial.printf("Gold: $%.2f/oz\n", gold);
    return true;
}

static bool fetchUs(String& error) {
    if (!isConfigured(TWELVE_DATA_API_KEY)) {
        error = "no Twelve Data key in secrets.h";
        return false;
    }
    std::vector<std::string> symbols = {"SPY"};
    for (const std::string& s : holdings.usSymbols) {
        if (s != "SPY") symbols.push_back(s);
    }
    String url = "https://api.twelvedata.com/price?symbol=" + join(symbols) +
                 "&apikey=" + TWELVE_DATA_API_KEY;
    String body;
    if (!httpsGet(url.c_str(), body, error)) {
        return false;
    }
    std::map<std::string, double> found;
    if (parseTwelveDataPrices(body.c_str(), symbols, found) == 0) {
        // e.g. {"code":429,"message":"You have run out of API credits..."}
        error = unexpectedResponse(body);
        return false;
    }
    for (const auto& kv : found) {
        quoteMap[kv.first] = Quote{kv.second, Currency::USD};
    }
    if (found.count("SPY")) spy = found["SPY"];
    Serial.printf("Twelve Data: %u of %u symbol(s)\n", (unsigned)found.size(),
                  (unsigned)symbols.size());
    if (found.size() < symbols.size()) {
        for (const std::string& s : symbols) {
            if (!found.count(s)) Serial.printf("  no price for %s\n", s.c_str());
        }
    }
    return true;
}

static bool fetchEu(String& error) {
    String failed;
    for (const std::string& symbol : holdings.euSymbols) {
        String url = String("https://query1.finance.yahoo.com/v8/finance/chart/") +
                     symbol.c_str() + "?range=1d&interval=1d";
        String body, symbolError;
        double price = 0.0;
        std::string currency;
        // Yahoo rejects requests that don't look like a browser (HTTP 429).
        if (!httpsGet(url.c_str(), body, symbolError, "User-Agent", "Mozilla/5.0")) {
            failed = String(symbol.c_str()) + " " + symbolError;
            continue;
        }
        if (!parseYahooChartPrice(body.c_str(), price, currency)) {
            failed = String(symbol.c_str()) + " " + unexpectedResponse(body);
            continue;
        }
        // Only USD/EUR are supported (e.g. London's GBp is not).
        if (currency == "USD" || currency == "EUR") {
            quoteMap[symbol] = Quote{price, currency == "USD" ? Currency::USD : Currency::EUR};
            Serial.printf("Yahoo: %s %.2f %s\n", symbol.c_str(), price, currency.c_str());
        } else {
            Serial.printf("Yahoo: %s is quoted in %s - not supported\n", symbol.c_str(),
                          currency.c_str());
        }
    }
    if (!failed.isEmpty()) {
        error = failed;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Scheduler
// ---------------------------------------------------------------------------

enum class Session { ALWAYS, US, XETRA };  // when prices can change

struct Feed {
    const char* name;
    uint32_t refreshMs;  // after a successful fetch
    uint32_t retryMs;    // after a failed fetch
    Session session;
    bool (*fetch)(String& error);

    bool attempted = false;
    bool lastOk = false;
    uint32_t lastAttemptAt = 0;        // millis()
    bool lastAttemptWhileOpen = false; // was the session open at the last attempt?
    String error;
};

static const uint32_t kMinute = 60 * 1000;

static Feed feeds[] = {
    // name           refresh       retry        session          fetch
    {"EUR/USD",     60 * kMinute, 1 * kMinute, Session::ALWAYS, fetchFx},
    {"CoinGecko",   1 * kMinute,  kMinute / 2, Session::ALWAYS, fetchCrypto},
    {"gold-api",    5 * kMinute,  1 * kMinute, Session::ALWAYS, fetchGold},
    {"Twelve Data", 5 * kMinute,  1 * kMinute, Session::US,     fetchUs},  // set in setHoldings
    {"Yahoo",       5 * kMinute,  2 * kMinute, Session::XETRA,  fetchEu},
};
static Feed& twelveData = feeds[3];

static bool isSessionOpen(Session session) {
    if (session == Session::ALWAYS) return true;
    if (!timesync::isSynced()) return false;
    int64_t utc = timesync::nowUtc();
    return session == Session::US ? isUsMarketOpen(utc) : isXetraOpen(utc);
}

static bool isDue(const Feed& f, uint32_t now) {
    if (!f.attempted) return true;  // first fetch right after boot, open or not
    uint32_t wait = f.lastOk ? f.refreshMs : f.retryMs;
    // `now - lastAttemptAt` stays correct even when millis() wraps around (~49 days).
    if (now - f.lastAttemptAt < wait) return false;
    if (f.session == Session::ALWAYS || !f.lastOk) return true;
    // A closed market's price doesn't change. One more fetch right after the
    // close (last attempt was while open) catches the closing price.
    return isSessionOpen(f.session) || f.lastAttemptWhileOpen;
}

bool usdPerEurOn(const std::string& date, double& rate, String& error) {
    // For weekends/holidays Frankfurter returns the last working day's rate.
    String url = String("https://api.frankfurter.dev/v1/") + date.c_str() + "?base=EUR&symbols=USD";
    String body;
    if (!httpsGet(url.c_str(), body, error)) {
        return false;
    }
    std::string rateDate;
    if (!parseFrankfurterRate(body.c_str(), "USD", rate, rateDate)) {
        error = unexpectedResponse(body);
        return false;
    }
    Serial.printf("EUR/USD on %s: %.4f (rate date %s)\n", date.c_str(), rate, rateDate.c_str());
    return true;
}

void setHoldings(const Holdings& h) {
    // A new position (trade added from the phone) should get its price right
    // away, not at the next regular refresh - which for a closed market could
    // be tomorrow. So a source whose list changed fetches on the next update().
    if (h.cryptoIds != holdings.cryptoIds) feeds[1].attempted = false;
    if (h.usSymbols != holdings.usSymbols) twelveData.attempted = false;
    if (h.euSymbols != holdings.euSymbols) feeds[4].attempted = false;
    holdings = h;
    // Twelve Data: 800 credits/day, 1 credit per symbol per call. Spread the
    // calls over the 6.5 h session so a day stays under ~700 credits.
    const uint32_t sessionMinutes = 390;
    const uint32_t dailyBudget = 700;
    uint32_t symbols = 1 + h.usSymbols.size();  // + SPY
    uint32_t minutes = (sessionMinutes * symbols + dailyBudget - 1) / dailyBudget;
    if (minutes < 5) minutes = 5;
    twelveData.refreshMs = minutes * kMinute;
    Serial.printf("Twelve Data: %u symbol(s), refresh every %u min while open\n",
                  (unsigned)symbols, (unsigned)minutes);
    if (symbols > 8) {
        Serial.println("  warning: more than 8 symbols exceeds the 8 credits/minute limit");
    }
}

bool update(uint32_t nowMs) {
    for (Feed& f : feeds) {
        if (!isDue(f, nowMs)) continue;
        f.attempted = true;
        f.lastAttemptAt = nowMs;
        f.lastAttemptWhileOpen = isSessionOpen(f.session);
        f.lastOk = f.fetch(f.error);
        if (f.lastOk) {
            f.error = "";
        } else {
            Serial.printf("%s failed: %s\n", f.name, f.error.c_str());
        }
        return true;
    }
    return false;
}

const std::map<std::string, Quote>& quotes() { return quoteMap; }
double usdPerEur() { return fxRate; }
double btcUsd() { return btc; }
double goldUsd() { return gold; }
double spyUsd() { return spy; }

bool allAttempted() {
    for (const Feed& f : feeds) {
        if (!f.attempted) return false;
    }
    return true;
}

String firstError() {
    for (const Feed& f : feeds) {
        if (f.attempted && !f.lastOk) return String(f.name) + ": " + f.error;
    }
    return "";
}

}  // namespace prices
