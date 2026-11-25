#include "TradeJson.h"

#include <ArduinoJson.h>

#include <cstring>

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
    if (t.date.size() != 10) return "date must be YYYY-MM-DD";
    if (t.fee < 0.0) return "fee can't be negative";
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
