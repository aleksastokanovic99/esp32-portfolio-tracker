// The board's files in flash (LittleFS):
//   /trades.json    all trades - the same JSON format the web UI and the dev
//                   server use; written when a trade is added/deleted/imported
//   /settings.json  settings changed from the phone (e.g. hide amounts)

#pragma once

#include <Arduino.h>

#include <vector>

#include "Ledger.h"
#include "SettingsJson.h"

namespace tradestore {

// Mounts the file system. On a new board (never formatted) it creates an
// empty one; a damaged one is left alone. Returns false (and describes why)
// if it can't mount.
bool begin(String& error);

// Reads and parses /trades.json. A missing file means "no trades yet".
bool load(std::vector<Trade>& trades, String& error);

// Replaces /trades.json with `trades`. Safe against power loss: the new
// content goes to a temporary file first, which then replaces the old one
// in one step - so the file is always either the old or the new version.
bool save(const std::vector<Trade>& trades, String& error);

// The raw content of /trades.json for GET /api/trades ("[]" if missing).
String readRaw();

// /settings.json; defaults when it doesn't exist yet. Saved the same safe way.
Settings loadSettings();
bool saveSettings(const Settings& settings, String& error);

}  // namespace tradestore
