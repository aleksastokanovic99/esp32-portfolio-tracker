#include "ApiJson.h"

#include <ArduinoJson.h>

const char* currencyName(Currency currency) {
    return currency == Currency::USD ? "USD" : "EUR";
}

const char* assetTypeName(AssetType type) {
    switch (type) {
        case AssetType::CRYPTO: return "CRYPTO";
        case AssetType::GOLD:   return "GOLD";
        default:                return "STOCK";
    }
}

std::string portfolioToJson(const Portfolio& portfolio,
                            const std::map<std::string, AssetInfo>& assets, double usdPerEur) {
    JsonDocument out;
    out["ok"] = true;
    out["usdPerEur"] = usdPerEur;

    JsonObject totals = out["totals"].to<JsonObject>();
    totals["investedEur"] = portfolio.totalInvestedEur();
    totals["valueEur"] = portfolio.totalValueEur();
    totals["realisedPnlEur"] = portfolio.totalRealisedPnlEur();
    totals["realisedCostEur"] = portfolio.totalRealisedCostEur();  // base of the realised %
    totals["unrealisedPnlEur"] = portfolio.totalUnrealisedPnlEur();

    JsonArray positions = out["positions"].to<JsonArray>();
    for (const Position& p : portfolio.positions()) {
        AssetInfo a;
        auto found = assets.find(p.id());
        if (found != assets.end()) a = found->second;

        JsonObject o = positions.add<JsonObject>();
        o["id"] = p.id();
        o["symbol"] = a.symbol;
        o["name"] = a.name;
        o["assetType"] = assetTypeName(a.assetType);
        o["currency"] = currencyName(p.currency());
        o["open"] = p.quantity() > 0.0;
        o["hasPrice"] = p.hasCurrentPrice();
        o["quantity"] = p.quantity();  // gold: grams
        // Prices in market units (gold: per troy ounce), position currency.
        o["avgBuyPrice"] = positionPriceToMarketUnit(a.assetType, p.avgBuyPrice());
        o["currentPrice"] = positionPriceToMarketUnit(a.assetType, p.currentPrice());
        o["invested"] = p.invested();
        o["marketValue"] = p.marketValue();
        o["unrealisedPnl"] = p.unrealisedPnl();
        o["realisedPnl"] = p.realisedPnl();
        o["investedEur"] = p.investedEur();
        o["valueEur"] = portfolio.valueEur(p);
        o["unrealisedPnlEur"] = portfolio.unrealisedPnlEur(p);
        o["realisedPnlEur"] = p.realisedPnlEur();
        o["realisedCost"] = p.realisedCost();  // cost of the sold lots
        o["realisedCostEur"] = p.realisedCostEur();
    }

    std::string text;
    serializeJson(out, text);
    return text;
}

std::string errorJson(const std::string& error) {
    JsonDocument out;
    out["ok"] = false;
    out["error"] = error;  // ArduinoJson escapes quotes etc.
    std::string text;
    serializeJson(out, text);
    return text;
}
