// Ledger = the list of all trades. It is the single source of truth:
// the portfolio is never stored, it is always rebuilt by replaying the
// trades in date order. Deleting a trade therefore behaves exactly as if
// it never happened.

#pragma once

#include <string>
#include <vector>

#include "Portfolio.h"

enum class Side { BUY, SELL };
enum class AssetType { STOCK, CRYPTO, GOLD };

struct Trade {
    int id = 0;
    Side side = Side::BUY;
    AssetType assetType = AssetType::STOCK;
    std::string symbol;    // for display, e.g. "BTC"
    std::string name;      // for display, e.g. "Bitcoin" (optional)
    std::string priceId;   // unique id used for prices, e.g. "bitcoin"; also the position id
    double qty = 0.0;      // GOLD: grams
    double price = 0.0;    // GOLD: per troy ounce
    Currency currency = Currency::USD;
    std::string date;      // "YYYY-MM-DD"
    double usdPerEur = 0.0;  // EUR/USD rate on `date`; required for USD trades
    double fee = 0.0;        // broker commission for the whole trade, in `currency` (optional)
};

// Replays all trades (sorted by date, then id) into `portfolio`, which
// should be empty. Returns false at the first trade that can't be applied
// and describes it in `error`.
bool buildPortfolio(const std::vector<Trade>& trades, Portfolio& portfolio,
                    std::string& error);

// Would the ledger still be valid with `trade` added / with trade `id` removed?
// Used to reject the request before anything is changed.
bool canAddTrade(const std::vector<Trade>& trades, const Trade& trade, std::string& error);
bool canDeleteTrade(const std::vector<Trade>& trades, int id, std::string& error);

// Id for a new trade: one more than the highest id so far (1 for the first).
int nextTradeId(const std::vector<Trade>& trades);
