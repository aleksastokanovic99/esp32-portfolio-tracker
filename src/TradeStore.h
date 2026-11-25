// Trades stored in the board's flash file system (LittleFS), as /trades.json -
// the same JSON format the web UI and the dev server use.
//
// For now the file is put there from the PC: copy it to data/trades.json and
// run PlatformIO "Upload Filesystem Image". Later (v4) the board's own web
// server will write it when a trade is added from the phone.

#pragma once

#include <Arduino.h>

#include <vector>

#include "Ledger.h"

namespace tradestore {

// Mounts the file system. Returns false (and describes why) if it can't -
// e.g. no file system image has been uploaded yet.
bool begin(String& error);

// Reads and parses /trades.json. A missing file means "no trades yet".
bool load(std::vector<Trade>& trades, String& error);

// The raw content of /trades.json for GET /api/trades ("[]" if missing).
String readRaw();

}  // namespace tradestore
