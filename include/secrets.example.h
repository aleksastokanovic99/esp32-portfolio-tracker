// Template for secrets.h.
//
// 1. Copy this file to include/secrets.h
// 2. Fill in your real values
//
// include/secrets.h is listed in .gitignore, so your keys and WiFi password
// never end up on GitHub. This example file is committed so others can see
// which values they need to provide.
//
// Used by the ESP32 firmware and by the PC dev server (scripts/dev_server.ps1).

#pragma once

#define WIFI_SSID            "your-wifi-name"
#define WIFI_PASSWORD        "your-wifi-password"

#define TWELVE_DATA_API_KEY  "your-twelve-data-key"
#define COINGECKO_API_KEY    "your-coingecko-demo-key"

// Optional: a fixed IP address for the board, so a bookmark on the phone
// keeps working. Without these lines the router assigns the address (DHCP).
// Pick an address OUTSIDE the router's DHCP range ("lease pool" in the
// router's LAN settings), otherwise another device may get the same one.
// #define STATIC_IP            "192.168.0.9"
// #define STATIC_GATEWAY       "192.168.0.1"    // the router's address
// #define STATIC_SUBNET        "255.255.255.0"
