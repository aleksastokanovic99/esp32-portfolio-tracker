// Converts the trade list between JSON text and C++ Trade structs.
// Same JSON format as the REST API (see web/app.js), so the ESP32 can
// store exactly what the phone sends.
//
// Note on precision: ArduinoJson stores numbers with up to ~7 significant
// digits as float to save RAM (61193.12 -> 61193.117). That is a relative
// error of ~1e-7, invisible when values are shown with 2 decimals.

#pragma once

#include <string>
#include <vector>

#include "Ledger.h"

// Parses a JSON array of trades. Returns false and describes the problem
// in `error` if the JSON or any trade in it is invalid.
bool parseTrades(const char* json, std::vector<Trade>& trades, std::string& error);
