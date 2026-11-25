#include "SymbolSearch.h"

#include <ArduinoJson.h>

#include <cstring>

static const size_t kMaxCoins = 8;

bool parseYahooSearch(const char* json, std::vector<SymbolMatch>& matches) {
    // A filter keeps only the fields we use, so the parsed document stays
    // small even though the response has many more fields.
    JsonDocument filter;
    JsonObject item = filter["quotes"][0].to<JsonObject>();
    for (const char* field : {"symbol", "quoteType", "longname", "shortname", "exchDisp"}) {
        item[field] = true;
    }
    JsonDocument doc;
    if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) return false;
    JsonArrayConst quotes = doc["quotes"];
    if (quotes.isNull()) return false;

    std::vector<SymbolMatch> result;
    for (JsonObjectConst q : quotes) {
        const char* type = q["quoteType"] | "";
        if (std::strcmp(type, "EQUITY") != 0 && std::strcmp(type, "ETF") != 0) continue;
        SymbolMatch m;
        m.symbol = q["symbol"] | "";
        if (m.symbol.empty()) continue;
        // longname is the full name, but not every result has one.
        m.name = q["longname"] | (q["shortname"] | m.symbol.c_str());
        m.exchange = q["exchDisp"] | "";
        m.priceId = m.symbol;
        result.push_back(m);
    }
    matches = result;
    return true;
}

bool parseCoinGeckoSearch(const char* json, std::vector<SymbolMatch>& matches) {
    // Skip the images, exchanges, NFTs... (~18 KB -> a few hundred bytes).
    JsonDocument filter;
    JsonObject item = filter["coins"][0].to<JsonObject>();
    for (const char* field : {"id", "name", "symbol"}) item[field] = true;

    JsonDocument doc;
    if (deserializeJson(doc, json, DeserializationOption::Filter(filter))) return false;
    JsonArrayConst coins = doc["coins"];
    if (coins.isNull()) return false;

    std::vector<SymbolMatch> result;
    for (JsonObjectConst c : coins) {
        if (result.size() == kMaxCoins) break;
        SymbolMatch m;
        m.priceId = c["id"] | "";
        m.symbol = c["symbol"] | "";
        m.name = c["name"] | "";
        if (m.priceId.empty() || m.symbol.empty()) continue;
        result.push_back(m);
    }
    matches = result;
    return true;
}

std::string symbolMatchesToJson(const std::vector<SymbolMatch>& matches) {
    JsonDocument doc;
    JsonArray array = doc.to<JsonArray>();
    for (const SymbolMatch& m : matches) {
        JsonObject o = array.add<JsonObject>();
        o["symbol"] = m.symbol;
        o["name"] = m.name;
        o["exchange"] = m.exchange;
        o["priceId"] = m.priceId;
    }
    std::string text;
    serializeJson(doc, text);
    return text;
}

std::string urlEncode(const std::string& text) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        bool safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (safe) {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }
    return out;
}
