// WiFi connection to the home network (credentials from include/secrets.h).
//
// The ESP32 works in "station" mode, like a phone: it joins an existing
// network and gets its IP address from the router (DHCP) - or uses a fixed
// address if STATIC_IP is set in secrets.h, so a bookmark on the phone
// always works.
// Note: the ESP32 only supports 2.4 GHz networks, not 5 GHz.

#pragma once

#include <Arduino.h>

namespace wifi {

// Starts connecting in the background and returns immediately.
// If the connection drops later (e.g. router restart), it reconnects by itself.
void begin();

bool isConnected();

// Local IP address, e.g. "192.168.1.47" ("0.0.0.0" while not connected).
String ipAddress();

}  // namespace wifi
