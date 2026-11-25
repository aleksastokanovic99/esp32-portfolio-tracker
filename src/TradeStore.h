// Trades stored in the board's flash file system (LittleFS), as /trades.json -
// the same JSON format the web UI and the dev server use.
//
// Since v4.2 the board writes the file itself when a trade is added or
// deleted from the phone.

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

// Replaces /trades.json with `trades`. Safe against power loss: the new
// content goes to a temporary file first, which then replaces the old one
// in one step - so the file is always either the old or the new version.
bool save(const std::vector<Trade>& trades, String& error);

// The raw content of /trades.json for GET /api/trades ("[]" if missing).
String readRaw();

}  // namespace tradestore
