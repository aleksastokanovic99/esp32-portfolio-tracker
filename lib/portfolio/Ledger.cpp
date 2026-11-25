#include "Ledger.h"

#include <algorithm>
#include <cstdio>

#include "Units.h"

// Human-readable description of a trade for error messages,
// e.g. "trade #5 (SELL 3 META on 2026-11-21)".
static std::string describe(const Trade& t) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "trade #%d (%s %g %s on %s)", t.id,
                  t.side == Side::BUY ? "BUY" : "SELL", t.qty, t.symbol.c_str(),
                  t.date.c_str());
    return buf;
}

bool buildPortfolio(const std::vector<Trade>& trades, Portfolio& portfolio,
                    std::string& error) {
    // Work on a sorted copy. "YYYY-MM-DD" strings sort correctly as plain
    // text, which is one reason that date format is so popular.
    std::vector<Trade> sorted = trades;
    std::sort(sorted.begin(), sorted.end(), [](const Trade& a, const Trade& b) {
        if (a.date != b.date) return a.date < b.date;
        return a.id < b.id;  // same day: order of entry
    });

    for (const Trade& t : sorted) {
        if (t.currency == Currency::USD && t.usdPerEur <= 0.0) {
            error = describe(t) + ": missing EUR/USD rate for the trade date";
            return false;
        }

        // Gold is entered per troy ounce but held in grams.
        double price = t.assetType == AssetType::GOLD ? pricePerGramFromTroyOunce(t.price)
                                                      : t.price;
        bool ok = false;
        if (t.side == Side::BUY) {
            ok = portfolio.buy(t.priceId, t.currency, t.qty, price, t.usdPerEur, t.fee);
            if (!ok) {
                const Position* p = portfolio.find(t.priceId);
                if (p != nullptr && p->currency() != t.currency) {
                    error = describe(t) + ": currency differs from earlier trades of this asset";
                } else {
                    error = describe(t) + ": invalid quantity, price or fee";
                }
            }
        } else {
            ok = portfolio.sell(t.priceId, t.qty, price, t.usdPerEur, t.fee);
            if (!ok) {
                const Position* p = portfolio.find(t.priceId);
                char held[64];
                std::snprintf(held, sizeof(held), "%g", p != nullptr ? p->quantity() : 0.0);
                error = describe(t) + ": not enough quantity, only " + held +
                        " held on that date";
            }
        }
        if (!ok) {
            return false;
        }
    }
    error.clear();
    return true;
}

bool canAddTrade(const std::vector<Trade>& trades, const Trade& trade, std::string& error) {
    std::vector<Trade> candidate = trades;
    candidate.push_back(trade);
    Portfolio scratch;
    return buildPortfolio(candidate, scratch, error);
}

bool canDeleteTrade(const std::vector<Trade>& trades, int id, std::string& error) {
    std::vector<Trade> candidate;
    bool found = false;
    for (const Trade& t : trades) {
        if (t.id == id) {
            found = true;
        } else {
            candidate.push_back(t);
        }
    }
    if (!found) {
        error = "trade not found";
        return false;
    }
    Portfolio scratch;
    if (!buildPortfolio(candidate, scratch, error)) {
        error = "can't delete: without it, " + error;
        return false;
    }
    return true;
}

int nextTradeId(const std::vector<Trade>& trades) {
    int highest = 0;
    for (const Trade& t : trades) highest = std::max(highest, t.id);
    return highest + 1;
}
