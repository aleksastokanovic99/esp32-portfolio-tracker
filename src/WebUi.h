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
//   GET    /api/trades        list of trades
//   POST   /api/trades        add a trade -> 201 + the saved trade (with id)
//   DELETE /api/trades/{id}   delete a trade -> 204
//   GET    /api/portfolio     positions + totals with the current prices
//   GET    /api/search?type=STOCK&q=vw   symbol search (Yahoo / CoinGecko)
//   POST   /api/trades/import replace ALL trades with a backup -> 200 + count
//   GET    /api/settings      {"hideAmounts":false}
//   PUT    /api/settings      change settings -> 200 + all settings

#pragma once

#include <Arduino.h>

namespace webui {

// Answer of a handler: JSON for success (2xx), a plain-text message for
// errors (the web page shows it as is).
struct Reply {
    int status;
    String body;
};

// What the API does comes from main.cpp, which owns the data.
struct Api {
    String (*tradesJson)();                 // GET /api/trades
    String (*portfolioJson)();              // GET /api/portfolio
    Reply (*addTrade)(const String& json);  // POST /api/trades
    Reply (*deleteTrade)(int id);           // DELETE /api/trades/{id}
    Reply (*search)(const String& type, const String& query);  // GET /api/search
    Reply (*importTrades)(const String& json);  // POST /api/trades/import
    String (*settingsJson)();                   // GET /api/settings
    Reply (*saveSettings)(const String& json);  // PUT /api/settings
};

void begin(const Api& api);

// Call when WiFi (re)connects: starts mDNS (portfolio.local).
void onWifiConnected();

// Call on every loop() pass: answers waiting requests.
void handle();

// Host name on the local network.
const char* const kHostName = "portfolio";

}  // namespace webui
