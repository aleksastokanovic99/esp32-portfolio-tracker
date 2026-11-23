#include "Valuation.h"

#include "Units.h"

std::map<std::string, AssetInfo> assetInfoFromTrades(const std::vector<Trade>& trades) {
    std::map<std::string, AssetInfo> info;
    std::map<std::string, std::string> latestDate;
    for (const Trade& t : trades) {
        // Keep the info from the newest trade (names can change, e.g. renames).
        if (latestDate.count(t.priceId) && latestDate[t.priceId] > t.date) continue;
        latestDate[t.priceId] = t.date;
        info[t.priceId] = AssetInfo{t.symbol, t.name, t.assetType};
    }
    return info;
}

double quoteToPositionPrice(const Quote& quote, AssetType type, Currency positionCurrency,
                            double usdPerEur) {
    if (quote.price <= 0.0) {
        return 0.0;
    }
    double price = quote.price;

    // 1) Currency: USD <-> EUR at today's rate.
    if (quote.currency != positionCurrency) {
        if (usdPerEur <= 0.0) {
            return 0.0;
        }
        price = (quote.currency == Currency::USD) ? price / usdPerEur   // USD -> EUR
                                                  : price * usdPerEur;  // EUR -> USD
    }

    // 2) Unit: gold is held in grams.
    if (type == AssetType::GOLD) {
        price = pricePerGramFromTroyOunce(price);
    }
    return price;
}

double positionPriceToMarketUnit(AssetType type, double price) {
    return type == AssetType::GOLD ? price * kGramsPerTroyOunce : price;
}

std::vector<std::string> applyQuotes(Portfolio& portfolio,
                                     const std::map<std::string, AssetInfo>& info,
                                     const std::map<std::string, Quote>& quotes,
                                     double usdPerEurToday) {
    portfolio.setEurUsdRate(usdPerEurToday);

    std::vector<std::string> missing;
    for (const Position& p : portfolio.positions()) {
        if (p.quantity() <= 0.0) {
            continue;  // closed position: only realised PnL matters, no price needed
        }
        auto q = quotes.find(p.id());
        auto i = info.find(p.id());
        double price = 0.0;
        if (q != quotes.end() && i != info.end()) {
            price = quoteToPositionPrice(q->second, i->second.assetType, p.currency(),
                                         usdPerEurToday);
        }
        if (price > 0.0) {
            portfolio.setCurrentPrice(p.id(), price);
        } else {
            missing.push_back(p.id());
        }
    }
    return missing;
}
