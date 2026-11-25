// Symbol search for the "New trade" form: the board forwards the phone's
// search to Yahoo (stocks/ETFs) or CoinGecko (crypto) and returns a short
// list. The browser can't ask Yahoo itself - Yahoo blocks cross-origin
// (CORS) requests from web pages.
//
// Only parsing / formatting lives here (no networking), so it is tested on
// the PC with real responses. Same results as Invoke-Search in
// scripts/dev_server.ps1.

#pragma once

#include <string>
#include <vector>

// One search result, as GET /api/search returns it.
struct SymbolMatch {
    std::string symbol;    // "VWCE.DE", "ETH"
    std::string name;      // "Vanguard FTSE All-World UCITS ETF USD Accumulation"
    std::string exchange;  // "XETRA" ("" for crypto)
    std::string priceId;   // id for the price APIs: Yahoo symbol or CoinGecko id
};

// Yahoo /v1/finance/search. Keeps only stocks and ETFs (Yahoo also returns
// futures, options, indices...). Returns false if the response has no
// "quotes" list (error / unexpected format); no matches is a valid result.
bool parseYahooSearch(const char* json, std::vector<SymbolMatch>& matches);

// CoinGecko /api/v3/search. Keeps the first 8 coins (sorted by market cap).
// Returns false if the response has no "coins" list (e.g. rate limited).
bool parseCoinGeckoSearch(const char* json, std::vector<SymbolMatch>& matches);

// JSON array for the web page:
//   [ { "symbol", "name", "exchange", "priceId" }, ... ]
std::string symbolMatchesToJson(const std::vector<SymbolMatch>& matches);

// Percent-encodes text for a URL query ("s&p 500" -> "s%26p%20500").
std::string urlEncode(const std::string& text);
