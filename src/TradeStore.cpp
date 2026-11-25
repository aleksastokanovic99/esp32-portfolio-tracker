#include "TradeStore.h"

#include <LittleFS.h>

#include <string>

#include "TradeJson.h"

namespace tradestore {

static const char* kTradesPath = "/trades.json";
static const char* kTradesTemp = "/trades.tmp";
static const char* kSettingsPath = "/settings.json";
static const char* kSettingsTemp = "/settings.tmp";

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

// Power lost between "remove old" and "rename new" in writeSafely(): the new
// version is complete in the temporary file, so finish the job.
static void recover(const char* path, const char* tempPath) {
    if (!LittleFS.exists(path) && LittleFS.exists(tempPath)) {
        Serial.printf("Recovering %s\n", tempPath);
        LittleFS.rename(tempPath, path);
    }
}

// Reads a whole file; false if it doesn't exist or can't be opened.
static bool readFile(const char* path, String& content) {
    if (!LittleFS.exists(path)) return false;
    File file = LittleFS.open(path, "r");
    if (!file) return false;
    content = file.readString();
    file.close();
    return true;
}

// Replaces `path` with `content`. The new content goes to `tempPath` first,
// which then replaces the old file in one step - so after a power loss the
// file is always either the old or the new version, never half of each.
static bool writeSafely(const char* path, const char* tempPath, const std::string& content,
                        String& error) {
    File file = LittleFS.open(tempPath, "w");
    if (!file) {
        error = "can't write to the file system";
        return false;
    }
    size_t written = file.write(reinterpret_cast<const uint8_t*>(content.data()), content.size());
    file.close();
    if (written != content.size()) {
        LittleFS.remove(tempPath);
        error = "file system full?";
        return false;
    }
    // LittleFS renames atomically and replaces the old file. Fallback in case
    // a file system version refuses to overwrite: remove the old file first
    // (not atomic, but the new content is already safe in the temporary file).
    bool renamed = LittleFS.rename(tempPath, path);
    if (!renamed) {
        LittleFS.remove(path);
        renamed = LittleFS.rename(tempPath, path);
    }
    if (!renamed) {
        error = String("can't replace ") + path;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------

bool begin(String& error) {
    // false = do NOT format automatically when mounting fails: formatting
    // would silently erase all trades if the file system was only damaged.
    if (!LittleFS.begin(false)) {
        error = "no file system - run Upload Filesystem Image";
        return false;
    }
    recover(kTradesPath, kTradesTemp);
    recover(kSettingsPath, kSettingsTemp);
    return true;
}

bool load(std::vector<Trade>& trades, String& error) {
    String json;
    if (!LittleFS.exists(kTradesPath)) {
        trades.clear();
        return true;  // no trades yet
    }
    if (!readFile(kTradesPath, json)) {
        error = "can't open trades.json";
        return false;
    }
    std::string parseError;
    if (!parseTrades(json.c_str(), trades, parseError)) {
        error = String("trades.json: ") + parseError.c_str();
        return false;
    }
    return true;
}

bool save(const std::vector<Trade>& trades, String& error) {
    std::string json = serializeTrades(trades);
    if (!writeSafely(kTradesPath, kTradesTemp, json, error)) return false;
    Serial.printf("Trades saved: %u trade(s), %u bytes\n", (unsigned)trades.size(),
                  (unsigned)json.size());
    return true;
}

String readRaw() {
    String json;
    return readFile(kTradesPath, json) ? json : String("[]");
}

Settings loadSettings() {
    Settings settings;  // defaults if the file is missing or broken
    String json;
    if (readFile(kSettingsPath, json)) {
        std::string error;
        if (!parseSettings(json.c_str(), settings, error)) {
            Serial.printf("settings.json ignored: %s\n", error.c_str());
        }
    }
    return settings;
}

bool saveSettings(const Settings& settings, String& error) {
    return writeSafely(kSettingsPath, kSettingsTemp, settingsToJson(settings), error);
}

}  // namespace tradestore
