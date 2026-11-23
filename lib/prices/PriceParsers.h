// Parsers that extract prices from the JSON responses of our price APIs.
//
// Only parsing lives here - no networking. That keeps this code pure C++
// so it can be unit-tested on a PC with real (saved) API responses.
// On the ESP32, the HTTP layer will download the JSON and pass it here.
//
// All parsers return false (and leave outputs untouched) when the JSON is
// malformed, the API reported an error, or the price is missing / not > 0.

#pragma once

#include <map>
#include <string>
#include <vector>

// CoinGecko /simple/price
//   {"bitcoin":{"usd":61193,"eur":56144}}
bool parseCoinGeckoPrice(const char* json, const char* coinId,
                         const char* vsCurrency, double& price);

// gold-api.com /price/XAU  -> price in USD per TROY OUNCE
//   {"currency":"USD","price":3642.10,"symbol":"XAU",...}
bool parseGoldApiPrice(const char* json, double& pricePerOunce);

// Frankfurter /v1/latest or /v1/YYYY-MM-DD with base=EUR
//   {"amount":1.0,"base":"EUR","date":"2025-03-14","rates":{"USD":1.0889}}
// `date` receives the date the rate is actually for. For weekends and
// holidays this is the last working day, not the requested date.
bool parseFrankfurterRate(const char* json, const char* currency,
                          double& rate, std::string& date);

// Twelve Data /price
//   one symbol : {"price":"350.16"}
//   batch      : {"AAPL":{"price":"350.16"},"SPY":{"price":"601.20"}}
// Note: prices come as STRINGS. The response format depends on how many
// symbols were requested, so we pass the requested list in.
// Returns how many symbols were parsed; failed ones are simply not in `prices`.
int parseTwelveDataPrices(const char* json, const std::vector<std::string>& symbols,
                          std::map<std::string, double>& prices);

// Yahoo Finance /v8/finance/chart/<SYMBOL>
//   {"chart":{"result":[{"meta":{"currency":"EUR","regularMarketPrice":165.04,...}}]}}
bool parseYahooChartPrice(const char* json, double& price, std::string& currency);
