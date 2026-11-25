#include "PositionList.h"

#include <algorithm>

#include "NumberFormat.h"

const char* const kHiddenAmount = "****";

std::vector<PositionLine> buildPositionLines(const Portfolio& portfolio,
                                             const std::map<std::string, AssetInfo>& assets,
                                             bool hideAmounts) {
    std::vector<PositionLine> lines;
    for (const Position& p : portfolio.positions()) {
        if (p.quantity() <= 0.0) continue;  // closed: shown only in the realised total

        AssetInfo info;
        auto found = assets.find(p.id());
        if (found != assets.end()) info = found->second;
        if (info.symbol.empty()) info.symbol = p.id();
        bool gold = info.assetType == AssetType::GOLD;
        const char* currency = p.currency() == Currency::USD ? "USD" : "EUR";

        PositionLine line;
        line.symbol = info.symbol;

        // Prices in market units (gold: per troy ounce), position currency.
        double avg = positionPriceToMarketUnit(info.assetType, p.avgBuyPrice());
        std::string now = p.hasCurrentPrice()
                              ? formatPrice(positionPriceToMarketUnit(info.assetType,
                                                                      p.currentPrice()))
                              : "--";
        std::string quantity = hideAmounts ? kHiddenAmount : formatQuantity(p.quantity());
        line.detail = quantity + (gold ? " g" : "") + " @ " +
                      formatPrice(avg) + " > " + now;

        if (!p.hasCurrentPrice()) {
            line.amount = "no price";
            line.tone = Tone::NO_PRICE;
            line.sortPercent = 0.0;
        } else {
            double pnl = p.unrealisedPnl();
            double pct = p.invested() > 0.0 ? pnl / p.invested() * 100.0 : 0.0;
            line.percent = formatPercent(pct, 0);
            line.amount = hideAmounts ? kHiddenAmount : formatSigned(pnl, 0) + " " + currency;
            line.sortPercent = pct;
            // Color only what is visibly non-zero ("0 USD" and "0%" stay white).
            bool shownAsZero = formatSigned(pnl, 0) == "0" && line.percent == "0%";
            line.tone = shownAsZero ? Tone::NEUTRAL : pnl > 0 ? Tone::GAIN : Tone::LOSS;
        }
        lines.push_back(line);
    }

    // Best % first; positions without a price at the end; ties by symbol.
    std::sort(lines.begin(), lines.end(), [](const PositionLine& a, const PositionLine& b) {
        bool aPriced = a.tone != Tone::NO_PRICE;
        bool bPriced = b.tone != Tone::NO_PRICE;
        if (aPriced != bPriced) return aPriced;
        if (a.sortPercent != b.sortPercent) return a.sortPercent > b.sortPercent;
        return a.symbol < b.symbol;
    });
    return lines;
}
