#include "PriceParsers.h"

#include <ArduinoJson.h>

#include <cstdlib>

// Reads a positive number from a JSON value that may be either a number
// (165.04) or a numeric string ("165.04", as Twelve Data sends it).
static bool readPositive(JsonVariantConst value, double& out) {
    double v = 0.0;
    if (value.is<double>()) {
        v = value.as<double>();
    } else if (value.is<const char*>()) {
        const char* text = value.as<const char*>();
        char* end = nullptr;
        v = std::strtod(text, &end);
        if (end == text || *end != '\0') {
            return false;  // not a clean number, e.g. "abc" or "12x"
        }
    } else {
        return false;  // missing (null), object, array, bool...
    }
    if (v <= 0.0) {
        return false;
    }
    out = v;
    return true;
}

bool parseCoinGeckoPrice(const char* json, const char* coinId,
                         const char* vsCurrency, double& price) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {  // non-zero error code = failure
        return false;
    }
    // Unknown coin -> CoinGecko returns {} -> this lookup is null.
    return readPositive(doc[coinId][vsCurrency], price);
}

bool parseGoldApiPrice(const char* json, double& pricePerOunce) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        return false;
    }
    return readPositive(doc["price"], pricePerOunce);
}

bool parseFrankfurterRate(const char* json, const char* currency,
                          double& rate, std::string& date) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        return false;
    }
    const char* d = doc["date"];
    double r = 0.0;
    if (d == nullptr || !readPositive(doc["rates"][currency], r)) {
        return false;
    }
    rate = r;
    date = d;
    return true;
}

int parseTwelveDataPrices(const char* json, const std::vector<std::string>& symbols,
                          std::map<std::string, double>& prices) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        return 0;
    }

    // Single symbol: the price is at the top level.
    if (symbols.size() == 1) {
        double p = 0.0;
        if (readPositive(doc["price"], p)) {
            prices[symbols[0]] = p;
            return 1;
        }
        return 0;
    }

    // Batch: one object per symbol. A symbol that failed has an error
    // object instead ({"code":400,"status":"error",...}) with no "price".
    int parsed = 0;
    for (const std::string& symbol : symbols) {
        double p = 0.0;
        if (readPositive(doc[symbol]["price"], p)) {
            prices[symbol] = p;
            parsed++;
        }
    }
    return parsed;
}

bool parseYahooChartPrice(const char* json, double& price, std::string& currency) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        return false;
    }
    // Unknown symbol -> "result": null -> lookups below are null.
    JsonVariantConst meta = doc["chart"]["result"][0]["meta"];
    const char* cur = meta["currency"];
    double p = 0.0;
    if (cur == nullptr || !readPositive(meta["regularMarketPrice"], p)) {
        return false;
    }
    price = p;
    currency = cur;
    return true;
}
