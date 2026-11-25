// portfolio_cli - runs the C++ portfolio logic from the command line.
//
// Lets the PC dev server (scripts/dev_server.ps1) use exactly the same
// C++ code the ESP32 will run, instead of re-implementing it in PowerShell.
//
// Usage:
//   portfolio_cli validate <trades.json>
//     Replays the trades and prints {"ok":true} or {"ok":false,"error":"..."}
//
//   portfolio_cli portfolio <trades.json> <market.json>
//     market.json: {"usdPerEur":1.09,"quotes":{"META":{"price":550,"currency":"USD"}}}
//     Prints positions + totals as JSON (see cmdPortfolio for the fields).
//
// Build: ./scripts/build_cli.sh  ->  build/portfolio_cli.exe

#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "ApiJson.h"
#include "Ledger.h"
#include "TradeJson.h"
#include "Valuation.h"

static bool readFile(const char* path, std::string& content) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    content = ss.str();
    return true;
}

// Prints the result as one line of JSON. ArduinoJson takes care of
// escaping quotes etc. inside the error message.
static int printResult(bool ok, const std::string& error) {
    JsonDocument out;
    out["ok"] = ok;
    if (!ok) out["error"] = error;
    std::string text;
    serializeJson(out, text);
    std::printf("%s\n", text.c_str());
    return 0;
}

static int cmdValidate(const char* path) {
    std::string json;
    if (!readFile(path, json)) {
        return printResult(false, std::string("can't read ") + path);
    }
    std::vector<Trade> trades;
    std::string error;
    if (!parseTrades(json.c_str(), trades, error)) {
        return printResult(false, error);
    }
    Portfolio portfolio;
    bool ok = buildPortfolio(trades, portfolio, error);
    return printResult(ok, error);
}

// Reads {"usdPerEur":1.09,"quotes":{"META":{"price":550,"currency":"USD"},...}}
static bool parseMarket(const std::string& json, double& usdPerEur,
                        std::map<std::string, Quote>& quotes, std::string& error) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) {
        error = "invalid market JSON";
        return false;
    }
    usdPerEur = doc["usdPerEur"] | 0.0;
    for (JsonPairConst kv : doc["quotes"].as<JsonObjectConst>()) {
        Quote q;
        q.price = kv.value()["price"] | 0.0;
        const char* cur = kv.value()["currency"] | "";
        if (std::strcmp(cur, "USD") == 0)      q.currency = Currency::USD;
        else if (std::strcmp(cur, "EUR") == 0) q.currency = Currency::EUR;
        else continue;   // unsupported currency (e.g. GBp) -> treated as missing
        quotes[kv.key().c_str()] = q;
    }
    return true;
}

static int cmdPortfolio(const char* tradesPath, const char* marketPath) {
    std::string tradesJson, marketJson, error;
    if (!readFile(tradesPath, tradesJson)) return printResult(false, std::string("can't read ") + tradesPath);
    if (!readFile(marketPath, marketJson)) return printResult(false, std::string("can't read ") + marketPath);

    std::vector<Trade> trades;
    if (!parseTrades(tradesJson.c_str(), trades, error)) return printResult(false, error);

    Portfolio portfolio;
    if (!buildPortfolio(trades, portfolio, error)) return printResult(false, error);

    double usdPerEur = 0.0;
    std::map<std::string, Quote> quotes;
    if (!parseMarket(marketJson, usdPerEur, quotes, error)) return printResult(false, error);

    std::map<std::string, AssetInfo> info = assetInfoFromTrades(trades);
    applyQuotes(portfolio, info, quotes, usdPerEur);

    // The same JSON the ESP32 sends for GET /api/portfolio (lib/api).
    std::printf("%s\n", portfolioToJson(portfolio, info, usdPerEur).c_str());
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "validate") == 0) {
        return cmdValidate(argv[2]);
    }
    if (argc == 4 && std::strcmp(argv[1], "portfolio") == 0) {
        return cmdPortfolio(argv[2], argv[3]);
    }
    std::fprintf(stderr,
                 "usage: portfolio_cli validate <trades.json>\n"
                 "       portfolio_cli portfolio <trades.json> <market.json>\n");
    return 2;
}
