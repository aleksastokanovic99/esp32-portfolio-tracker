#include "WifiConnection.h"

#include <WiFi.h>

#include "secrets.h"

namespace wifi {

// Human-readable text for the most common disconnect reason codes.
static const char* reasonText(uint8_t reason) {
    switch (reason) {
        case WIFI_REASON_NO_AP_FOUND:         return "network not found (name wrong, out of range or 5 GHz)";
        case WIFI_REASON_AUTH_FAIL:           return "authentication failed (wrong password?)";
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:   return "handshake timeout (usually wrong password)";
        case WIFI_REASON_ASSOC_FAIL:          return "association failed";
        case WIFI_REASON_BEACON_TIMEOUT:      return "signal lost";
        default:                              return "see ESP-IDF wifi_err_reason_t";
    }
}

static const char* authText(wifi_auth_mode_t mode) {
    switch (mode) {
        case WIFI_AUTH_OPEN:            return "open";
        case WIFI_AUTH_WEP:             return "WEP";
        case WIFI_AUTH_WPA_PSK:         return "WPA";
        case WIFI_AUTH_WPA2_PSK:        return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/WPA2";
        case WIFI_AUTH_WPA3_PSK:        return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/WPA3";
        default:                        return "other";
    }
}

// Diagnostics: prints every network the ESP32 can see (2.4 GHz only).
// Blocks for ~2-3 s, so it runs once at startup.
static void printVisibleNetworks() {
    Serial.println("Scanning WiFi networks...");
    int count = WiFi.scanNetworks();
    if (count <= 0) {
        Serial.println("  no networks found");
    }
    for (int i = 0; i < count; i++) {
        bool match = WiFi.SSID(i) == WIFI_SSID;
        Serial.printf("  %s \"%s\"  signal %d dBm  channel %d  %s\n",
                      match ? "->" : "  ", WiFi.SSID(i).c_str(), static_cast<int>(WiFi.RSSI(i)),
                      static_cast<int>(WiFi.channel(i)), authText(WiFi.encryptionType(i)));
    }
    Serial.printf("Looking for \"%s\" (%u characters)\n", WIFI_SSID,
                  (unsigned)strlen(WIFI_SSID));
    WiFi.scanDelete();
}

void begin() {
    WiFi.mode(WIFI_STA);                   // station = client of the router
    WiFi.setHostname("portfolio-tracker"); // name shown in the router's device list

    // Log why a connection attempt failed (called by the WiFi driver).
    WiFi.onEvent(
        [](WiFiEvent_t, WiFiEventInfo_t info) {
            uint8_t reason = info.wifi_sta_disconnected.reason;
            Serial.printf("WiFi disconnected, reason %u: %s\n", reason, reasonText(reason));
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

    printVisibleNetworks();

    WiFi.setAutoReconnect(true);           // rejoin automatically after a drop
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // non-blocking: connects in the background
}

bool isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

String ipAddress() {
    return WiFi.localIP().toString();
}

}  // namespace wifi
