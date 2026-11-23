// portfolio_cli - runs the C++ portfolio logic from the command line.
//
// Lets the PC dev server (scripts/dev_server.ps1) use exactly the same
// C++ code the ESP32 will run, instead of re-implementing it in PowerShell.
//
// Usage:
//   portfolio_cli validate <trades.json>
//     Replays the trades and prints {"ok":true} or {"ok":false,"error":"..."}
//
// Build: ./scripts/build_cli.sh  ->  build/portfolio_cli.exe

#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "Ledger.h"
#include "TradeJson.h"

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

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "validate") == 0) {
        return cmdValidate(argv[2]);
    }
    std::fprintf(stderr, "usage: portfolio_cli validate <trades.json>\n");
    return 2;
}
