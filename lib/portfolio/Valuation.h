// Applies current market prices ("quotes") to a portfolio.
//
// A quote comes in the currency and unit the market uses, which is not
// always how we hold the asset:
//   - gold is quoted in USD per troy ounce, but held in grams
//     and maybe bought in EUR
//   - VWCE.DE is quoted in EUR, but could have been bought in USD
// So every quote is converted to the position's currency (at today's
// EUR/USD rate) and unit before it is set.

#pragma once

#include <map>
#include <string>
#include <vector>

#include "Ledger.h"
#include "Portfolio.h"

struct Quote {
    double price = 0.0;              // market price (gold: per troy ounce)
    Currency currency = Currency::USD;
};

// Display information for each position, taken from its trades.
struct AssetInfo {
    std::string symbol;
    std::string name;
    AssetType assetType = AssetType::STOCK;
};

// priceId -> info (from the most recent trade of that asset).
std::map<std::string, AssetInfo> assetInfoFromTrades(const std::vector<Trade>& trades);

// Converts a market quote into the price per holding unit in `positionCurrency`.
// Returns 0 if it can't be converted (missing price or FX rate).
double quoteToPositionPrice(const Quote& quote, AssetType type, Currency positionCurrency,
                            double usdPerEur);

// Holding-unit price -> price as the market shows it (gold: per gram -> per ounce).
double positionPriceToMarketUnit(AssetType type, double price);

// Sets today's EUR/USD rate and the current price of every open position
// that has a quote. Returns the ids of open positions left without a price.
std::vector<std::string> applyQuotes(Portfolio& portfolio,
                                     const std::map<std::string, AssetInfo>& info,
                                     const std::map<std::string, Quote>& quotes,
                                     double usdPerEurToday);
