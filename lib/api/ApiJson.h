// JSON responses of the REST API - shared by the ESP32 web server and the PC
// dev server (through tools/portfolio_cli), so the format is defined once.
// Pure C++ + ArduinoJson, unit-tested on the PC.

#pragma once

#include <map>
#include <string>

#include "Portfolio.h"
#include "Valuation.h"

// GET /api/portfolio. `portfolio` must already have the current prices
// (see applyQuotes). Format:
//   { ok, usdPerEur,
//     totals: { investedEur, valueEur, realisedPnlEur, realisedCostEur, unrealisedPnlEur },
//     positions: [ { id, symbol, name, assetType, currency, open, hasPrice, quantity,
//                    avgBuyPrice, currentPrice, invested, marketValue, unrealisedPnl,
//                    realisedPnl, investedEur, valueEur, unrealisedPnlEur,
//                    realisedPnlEur, realisedCost, realisedCostEur }, ... ] }
// Prices are in market units (gold: per troy ounce) and the position's currency.
std::string portfolioToJson(const Portfolio& portfolio,
                            const std::map<std::string, AssetInfo>& assets, double usdPerEur);

// {"ok":false,"error":"..."} with proper escaping of the message.
std::string errorJson(const std::string& error);

const char* currencyName(Currency currency);
const char* assetTypeName(AssetType type);
