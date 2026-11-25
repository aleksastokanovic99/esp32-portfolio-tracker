// Converts trades between JSON text and C++ Trade structs.
// Same JSON format as the REST API (see web/app.js), so the board stores
// exactly what the phone sends - and the PC dev server can read it too.
//
// Precision: ArduinoJson reads decimals with up to ~7 significant digits as
// float (61193.12 -> 61193.117 in memory) but writes them back as the same
// text, so saving the file again and again never changes the numbers.

#pragma once

#include <string>
#include <vector>

#include "Ledger.h"

// Parses a JSON array of trades (the content of trades.json). Returns false
// and describes the problem in `error` if the JSON or any trade is invalid.
bool parseTrades(const char* json, std::vector<Trade>& trades, std::string& error);

// Parses ONE trade sent by the phone (POST /api/trades). Stricter than
// parseTrades, because it comes from outside: string lengths are limited.
// The id is ignored (the board assigns it); usdPerEur is ignored too (the
// board looks up the rate of the trade date itself).
bool parseNewTrade(const char* json, Trade& trade, std::string& error);

// The opposite of parseTrades: the content of trades.json.
std::string serializeTrades(const std::vector<Trade>& trades);

// One trade as a JSON object (the response to POST /api/trades).
std::string tradeToJson(const Trade& trade);

// Checks a backup file before it replaces all trades (POST /api/trades/import):
// valid trades, unique ids > 0, and a valid ledger (FIFO, no overselling,
// USD trades have their EUR/USD rate - backups made by Export always do).
bool parseImport(const char* json, std::vector<Trade>& trades, std::string& error);
