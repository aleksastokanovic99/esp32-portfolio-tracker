// Desktop tests for applying market quotes to the portfolio.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include "Units.h"
#include "Valuation.h"

static Trade buyTrade(int id, const char* priceId, AssetType type, double qty, double price,
                      Currency currency, double usdPerEur = 1.25) {
    Trade t;
    t.id = id;
    t.side = Side::BUY;
    t.assetType = type;
    t.symbol = priceId;
    t.priceId = priceId;
    t.qty = qty;
    t.price = price;
    t.currency = currency;
    t.date = "2026-01-15";
    t.usdPerEur = usdPerEur;
    return t;
}

static void test_quote_conversion() {
    std::printf("test_quote_conversion\n");
    Quote usd{110, Currency::USD};
    Quote eur{100, Currency::EUR};
    // Same currency -> unchanged.
    EXPECT_NEAR(quoteToPositionPrice(usd, AssetType::STOCK, Currency::USD, 1.1), 110);
    // USD quote, EUR position: 110 / 1.1 = 100.
    EXPECT_NEAR(quoteToPositionPrice(usd, AssetType::STOCK, Currency::EUR, 1.1), 100);
    // EUR quote, USD position: 100 * 1.1 = 110.
    EXPECT_NEAR(quoteToPositionPrice(eur, AssetType::STOCK, Currency::USD, 1.1), 110);
    // Conversion needed but no rate -> 0 (unknown).
    EXPECT_NEAR(quoteToPositionPrice(usd, AssetType::STOCK, Currency::EUR, 0), 0);
    // Gold: per ounce -> per gram, after currency conversion.
    Quote gold{3110.34768 * 1.1, Currency::USD};
    EXPECT_NEAR(quoteToPositionPrice(gold, AssetType::GOLD, Currency::EUR, 1.1), 100);
    EXPECT_NEAR(positionPriceToMarketUnit(AssetType::GOLD, 100), 3110.34768);
    EXPECT_NEAR(positionPriceToMarketUnit(AssetType::STOCK, 100), 100);
}

static void test_apply_quotes_and_missing_prices() {
    std::printf("test_apply_quotes_and_missing_prices\n");
    std::vector<Trade> trades = {
        buyTrade(1, "META", AssetType::STOCK, 10, 500, Currency::USD, 1.25),  // 4000 EUR
        buyTrade(2, "VWCE.DE", AssetType::STOCK, 2, 100, Currency::EUR),      // 200 EUR
    };
    Portfolio pf;
    std::string error;
    EXPECT_TRUE(buildPortfolio(trades, pf, error));

    std::map<std::string, Quote> quotes = {{"META", Quote{550, Currency::USD}}};
    auto missing = applyQuotes(pf, assetInfoFromTrades(trades), quotes, 1.10);

    EXPECT_TRUE(missing.size() == 1 && missing[0] == "VWCE.DE");
    EXPECT_NEAR(pf.find("META")->currentPrice(), 550);

    // VWCE has no price: valued at cost, so it adds 0 unrealised PnL.
    const Position* vwce = pf.find("VWCE.DE");
    EXPECT_TRUE(!vwce->hasCurrentPrice());
    EXPECT_NEAR(vwce->marketValue(), 200);
    EXPECT_NEAR(pf.unrealisedPnlEur(*vwce), 0);

    EXPECT_NEAR(pf.totalInvestedEur(), 4200);
    EXPECT_NEAR(pf.totalValueEur(), 5000 + 200);
    EXPECT_NEAR(pf.totalUnrealisedPnlEur(), 1000);
}

static void test_asset_info_uses_latest_trade() {
    std::printf("test_asset_info_uses_latest_trade\n");
    Trade a = buyTrade(1, "bitcoin", AssetType::CRYPTO, 1, 100, Currency::EUR);
    a.symbol = "BTC";
    a.name = "Old name";
    a.date = "2026-02-01";
    Trade b = a;
    b.id = 2;
    b.name = "Bitcoin";
    b.date = "2026-03-01";
    auto info = assetInfoFromTrades({b, a});   // order of the list doesn't matter
    EXPECT_TRUE(info["bitcoin"].name == "Bitcoin");
    EXPECT_TRUE(info["bitcoin"].symbol == "BTC");
    EXPECT_TRUE(info["bitcoin"].assetType == AssetType::CRYPTO);
}

int main() {
    test_quote_conversion();
    test_apply_quotes_and_missing_prices();
    test_asset_info_uses_latest_trade();
    return reportResults();
}
