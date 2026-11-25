// Symbol search for the phone's "New trade" form: forwards the query to
// Yahoo (stocks/ETFs) or CoinGecko (crypto). The parsing is in
// lib/prices/SymbolSearch (unit-tested on the PC); this is the network part.

#pragma once

#include <Arduino.h>

#include <string>
#include <vector>

#include "SymbolSearch.h"

namespace search {

// `type` is "STOCK" or "CRYPTO". Blocks for one HTTPS request (0.5-2 s).
bool find(const String& type, const String& query, std::vector<SymbolMatch>& matches,
          String& error);

}  // namespace search
