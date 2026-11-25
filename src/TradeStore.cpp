#include "TradeStore.h"

#include <LittleFS.h>
#include <esp_partition.h>

#include <cstring>
#include <string>

#include "TradeJson.h"

namespace tradestore {

// The data partition in partitions.csv (named "spiffs" for historical
// reasons - it holds LittleFS) and the LittleFS block size on the ESP32.
static const char* kPartitionLabel = "spiffs";
static const size_t kBlockSize = 4096;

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

// Has a LittleFS ever been created on the data partition? Every LittleFS
// starts with a superblock in block 0 or 1 that contains the word "littlefs".
// A new board (or one with leftovers of another firmware) doesn't have it.
static bool hasLittleFsSignature() {
    const esp_partition_t* partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, kPartitionLabel);
    if (partition == nullptr) return true;  // can't check -> play safe, don't format

    static const char kMagic[] = "littlefs";
    const size_t magicLength = sizeof(kMagic) - 1;
    static uint8_t block[kBlockSize];  // static: 4 KB is too much for the 8 KB loop stack
    for (size_t b = 0; b < 2; b++) {  // the superblock is a pair: blocks 0 and 1
        if (esp_partition_read(partition, b * kBlockSize, block, kBlockSize) != ESP_OK) {
            return true;  // can't check -> play safe
        }
        for (size_t i = 0; i + magicLength <= kBlockSize; i++) {
            if (std::memcmp(block + i, kMagic, magicLength) == 0) return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------

bool begin(String& error) {
    // false = do NOT format automatically when mounting fails: formatting
    // would silently erase all trades if the file system was only damaged.
    if (!LittleFS.begin(false)) {
        if (hasLittleFsSignature()) {
            // Our file system is there but unreadable: keep it, the trades
            // may still be recoverable. See README "Troubleshooting".
            error = "file system damaged - see README";
            return false;
        }
        // Never formatted (new board, or leftovers of the factory demo):
        // there is nothing of ours to lose, so create an empty file system.
        Serial.println("No file system yet - formatting (first start)");
        if (!LittleFS.format() || !LittleFS.begin(false)) {
            error = "can't create the file system";
            return false;
        }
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
