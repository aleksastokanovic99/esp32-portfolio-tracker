// The board's web server: serves the phone UI and the REST API on port 80.
//
// It is the board's version of scripts/dev_server.ps1 - same URLs, same JSON,
// so web/app.js works with both. The page files (index.html, app.js,
// style.css) are built into the firmware (board_build.embed_files in
// platformio.ini); the file system only holds the trades.
//
// The server is synchronous: loop() calls handle(), which answers waiting
// requests one at a time. Simple and safe (no code runs in parallel); the
// price: while the board fetches a price (0.5-2 s), a request waits.
//
// Also announces the board as http://portfolio.local (mDNS), so the phone
// doesn't need the IP address.
//
// v4.1: read-only - GET /api/trades and GET /api/portfolio.

#pragma once

#include <Arduino.h>

namespace webui {

// What the API returns comes from main.cpp, which owns the data.
struct Api {
    String (*tradesJson)();     // GET /api/trades
    String (*portfolioJson)();  // GET /api/portfolio
};

void begin(const Api& api);

// Call when WiFi (re)connects: starts mDNS (portfolio.local).
void onWifiConnected();

// Call on every loop() pass: answers waiting requests.
void handle();

// Host name on the local network.
const char* const kHostName = "portfolio";

}  // namespace webui
