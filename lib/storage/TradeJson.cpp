#include "TradeJson.h"

#include <ArduinoJson.h>

#include <cctype>
#include <cstring>

// "YYYY-MM-DD" with digits in the right places and a plausible month/day.
static bool isValidDate(const std::string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (size_t i : {0, 1, 2, 3, 5, 6, 8, 9}) {
        if (!std::isdigit(static_cast<unsigned char>(d[i]))) return false;
    }
    int month = std::stoi(d.substr(5, 2));
    int day = std::stoi(d.substr(8, 2));
    return month >= 1 && month <= 12 && day >= 1 && day <= 31;
}

// Reads one trade object. Returns an error message, or "" on success.
static std::string parseTrade(JsonObjectConst obj, Trade& t) {
    t.id = obj["id"] | 0;   // `| default` = value to use if the field is missing

    const char* side = obj["side"] | "";
    if (std::strcmp(side, "BUY") == 0)       t.side = Side::BUY;
    else if (std::strcmp(side, "SELL") == 0) t.side = Side::SELL;
    else return "invalid side";

    const char* type = obj["assetType"] | "";
    if (std::strcmp(type, "STOCK") == 0)       t.assetType = AssetType::STOCK;
    else if (std::strcmp(type, "CRYPTO") == 0) t.assetType = AssetType::CRYPTO;
    else if (std::strcmp(type, "GOLD") == 0)   t.assetType = AssetType::GOLD;
    else return "invalid assetType";

    const char* currency = obj["currency"] | "";
    if (std::strcmp(currency, "USD") == 0)      t.currency = Currency::USD;
    else if (std::strcmp(currency, "EUR") == 0) t.currency = Currency::EUR;
    else return "invalid currency";

    t.symbol = obj["symbol"] | "";
    t.name = obj["name"] | "";
    t.priceId = obj["priceId"] | "";
    t.date = obj["date"] | "";
    t.qty = obj["qty"] | 0.0;
    t.price = obj["price"] | 0.0;
    t.usdPerEur = obj["usdPerEur"] | 0.0;   // optional for EUR trades
    t.fee = obj["fee"] | 0.0;               // optional, older trades have none

    if (t.symbol.empty() || t.priceId.empty()) return "symbol and priceId are required";
    if (!isValidDate(t.date)) return "date must be YYYY-MM-DD";
    if (!(t.qty > 0.0)) return "qty must be > 0";      // !(x > 0) also catches NaN
    if (!(t.price > 0.0)) return "price must be > 0";
    if (!(t.fee >= 0.0)) return "fee can't be negative";
    return "";
}

bool parseTrades(const char* json, std::vector<Trade>& trades, std::string& error) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        error = std::string("invalid JSON: ") + err.c_str();
        return false;
    }
    if (!doc.is<JsonArrayConst>()) {
        error = "expected a JSON array of trades";
        return false;
    }

    std::vector<Trade> result;
    for (JsonObjectConst obj : doc.as<JsonArrayConst>()) {
        Trade t;
        std::string problem = parseTrade(obj, t);
        if (!problem.empty()) {
            error = "trade #" + std::to_string(t.id) + ": " + problem;
            return false;
        }
        result.push_back(t);
    }
    trades = result;
    error.clear();
    return true;
}

bool parseNewTrade(const char* json, Trade& trade, std::string& error) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        error = std::string("invalid JSON: ") + err.c_str();
        return false;
    }
    if (!doc.is<JsonObjectConst>()) {
        error = "expected a trade object";
        return false;
    }
    Trade t;
    error = parseTrade(doc.as<JsonObjectConst>(), t);
    if (!error.empty()) return false;

    // Limits keep a buggy or hostile client from filling the flash.
    if (t.symbol.size() > 20 || t.priceId.size() > 60 || t.name.size() > 100) {
        error = "symbol, priceId or name is too long";
        return false;
    }
    t.id = 0;           // assigned by the board
    t.usdPerEur = 0.0;  // looked up by the board for the trade date
    trade = t;
    return true;
}

// The inverse of parseTrade.
static void writeTrade(JsonObject o, const Trade& t) {
    o["id"] = t.id;
    o["side"] = t.side == Side::BUY ? "BUY" : "SELL";
    o["assetType"] = t.assetType == AssetType::CRYPTO ? "CRYPTO"
                     : t.assetType == AssetType::GOLD ? "GOLD"
                                                      : "STOCK";
    o["symbol"] = t.symbol;
    o["name"] = t.name;
    o["priceId"] = t.priceId;
    o["qty"] = t.qty;
    o["price"] = t.price;
    o["currency"] = t.currency == Currency::USD ? "USD" : "EUR";
    o["date"] = t.date;
    if (t.usdPerEur > 0.0) o["usdPerEur"] = t.usdPerEur;  // only USD trades need it
    o["fee"] = t.fee;
}

std::string serializeTrades(const std::vector<Trade>& trades) {
    JsonDocument doc;
    JsonArray array = doc.to<JsonArray>();
    for (const Trade& t : trades) writeTrade(array.add<JsonObject>(), t);
    std::string text;
    serializeJson(doc, text);
    return text;
}

std::string tradeToJson(const Trade& trade) {
    JsonDocument doc;
    writeTrade(doc.to<JsonObject>(), trade);
    std::string text;
    serializeJson(doc, text);
    return text;
}

bool parseImport(const char* json, std::vector<Trade>& trades, std::string& error) {
    std::vector<Trade> parsed;
    if (!parseTrades(json, parsed, error)) return false;

    std::vector<int> ids;
    for (const Trade& t : parsed) {
        if (t.id <= 0) {
            error = "every trade needs an id > 0";
            return false;
        }
        for (int id : ids) {
            if (id == t.id) {
                error = "trade id " + std::to_string(t.id) + " is used twice";
                return false;
            }
        }
        ids.push_back(t.id);
    }
    Portfolio scratch;
    if (!buildPortfolio(parsed, scratch, error)) return false;

    trades = parsed;
    return true;
}
