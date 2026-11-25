// Market prices for the screen and the portfolio: WHAT to fetch, from WHERE
// and WHEN - the board's version of Get-MarketData in scripts/dev_server.ps1.
//
//   source       what                                   refresh
//   Frankfurter  today's EUR/USD                        1 h
//   CoinGecko    BTC + all crypto positions (1 call)    60 s
//   gold-api     gold (USD per troy ounce)              5 min
//   Twelve Data  SPY + all US positions (1 call)        while the US market is open,
//                                                       interval sized to the credit budget
//   Yahoo        European positions (1 call each)       while XETRA is open
//
// update() runs at most ONE source per call, because a single HTTPS request
// takes 0.5-2 s on the ESP32 and the board should stay responsive.

#pragma once

#include <Arduino.h>

#include <map>
#include <string>
#include <vector>

#include "Valuation.h"

namespace prices {

// The open positions that need a price, grouped by price source.
struct Holdings {
    std::vector<std::string> cryptoIds;              // CoinGecko ids, e.g. "ethereum"
    std::map<std::string, Currency> cryptoCurrency;  // fetch each in its position's currency
    std::vector<std::string> usSymbols;              // no exchange suffix, e.g. "META"
    std::vector<std::string> euSymbols;              // with suffix, e.g. "VWCE.DE"
};

// Can be called again later (trades added/deleted): sources whose list
// changed fetch on the next update().
void setHoldings(const Holdings& holdings);

// EUR/USD rate (USD per 1 EUR) on a past date, "YYYY-MM-DD" (Frankfurter).
// Needed when a USD trade is added. Blocks for one HTTPS request.
bool usdPerEurOn(const std::string& date, double& rate, String& error);

// Fetches from the first source that is due. Returns true if one was run.
bool update(uint32_t nowMs);

// Latest prices of the positions, by priceId (input for applyQuotes).
const std::map<std::string, Quote>& quotes();

// Today's EUR/USD rate (USD per 1 EUR), 0 until the first successful fetch.
double usdPerEur();

// Prices shown in the market rows, in USD; 0 = not fetched yet.
double btcUsd();
double goldUsd();
double spyUsd();

// True once every source has been tried at least once.
bool allAttempted();

// "SPY: HTTP 429" for the first failing source, or "" if all are fine.
String firstError();

}  // namespace prices
