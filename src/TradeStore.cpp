#include "TradeStore.h"

#include <LittleFS.h>

#include <string>

#include "TradeJson.h"

namespace tradestore {

static const char* kPath = "/trades.json";
static const char* kTempPath = "/trades.tmp";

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
    // Power lost between "remove old" and "rename new" in save(): the new
    // version is complete in trades.tmp, so finish the job.
    if (!LittleFS.exists(kPath) && LittleFS.exists(kTempPath)) {
        Serial.println("Trades: recovering trades.tmp");
        LittleFS.rename(kTempPath, kPath);
    }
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

bool save(const std::vector<Trade>& trades, String& error) {
    std::string json = serializeTrades(trades);

    File file = LittleFS.open(kTempPath, "w");
    if (!file) {
        error = "can't write to the file system";
        return false;
    }
    size_t written = file.write(reinterpret_cast<const uint8_t*>(json.data()), json.size());
    file.close();
    if (written != json.size()) {
        LittleFS.remove(kTempPath);
        error = "file system full?";
        return false;
    }
    // LittleFS renames atomically and replaces the old file. Fallback in case
    // a file system version refuses to overwrite: remove the old file first
    // (not atomic, but the new content is already safe in trades.tmp).
    bool renamed = LittleFS.rename(kTempPath, kPath);
    if (!renamed) {
        LittleFS.remove(kPath);
        renamed = LittleFS.rename(kTempPath, kPath);
    }
    if (!renamed) {
        error = "can't replace trades.json";
        return false;
    }
    Serial.printf("Trades saved: %u trade(s), %u bytes\n", (unsigned)trades.size(),
                  (unsigned)json.size());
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
