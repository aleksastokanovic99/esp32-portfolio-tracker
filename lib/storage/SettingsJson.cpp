#include "SettingsJson.h"

#include <ArduinoJson.h>

bool parseSettings(const char* json, Settings& settings, std::string& error) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, json);
    if (err) {
        error = std::string("invalid JSON: ") + err.c_str();
        return false;
    }
    if (!doc.is<JsonObjectConst>()) {
        error = "expected a settings object";
        return false;
    }
    Settings result = settings;
    JsonVariantConst hide = doc["hideAmounts"];
    if (!hide.isNull()) {
        if (!hide.is<bool>()) {
            error = "hideAmounts must be true or false";
            return false;
        }
        result.hideAmounts = hide.as<bool>();
    }
    settings = result;
    error.clear();
    return true;
}

std::string settingsToJson(const Settings& settings) {
    JsonDocument doc;
    doc["hideAmounts"] = settings.hideAmounts;
    std::string text;
    serializeJson(doc, text);
    return text;
}
