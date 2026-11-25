#include "TradeStore.h"

#include <LittleFS.h>

#include <string>

#include "TradeJson.h"

namespace tradestore {

static const char* kPath = "/trades.json";

bool begin(String& error) {
    // false = do NOT format automatically when mounting fails: formatting
    // would silently erase all trades if the file system was only damaged.
    if (!LittleFS.begin(false)) {
        error = "no file system - run Upload Filesystem Image";
        return false;
    }
    return true;
}

bool load(std::vector<Trade>& trades, String& error) {
    if (!LittleFS.exists(kPath)) {
        trades.clear();
        return true;  // no trades yet
    }
    File file = LittleFS.open(kPath, "r");
    if (!file) {
        error = "can't open trades.json";
        return false;
    }
    String json = file.readString();
    file.close();

    std::string parseError;
    if (!parseTrades(json.c_str(), trades, parseError)) {
        error = String("trades.json: ") + parseError.c_str();
        return false;
    }
    return true;
}

String readRaw() {
    if (!LittleFS.exists(kPath)) return "[]";
    File file = LittleFS.open(kPath, "r");
    if (!file) return "[]";
    String json = file.readString();
    file.close();
    return json;
}

}  // namespace tradestore
