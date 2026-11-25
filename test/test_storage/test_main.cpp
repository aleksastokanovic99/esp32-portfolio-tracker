// Desktop tests for reading trades from JSON.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <string>

#include "TradeJson.h"

static void test_parse_valid_trades() {
    std::printf("test_parse_valid_trades\n");
    const char* json = R"([
        {"id":1,"side":"BUY","assetType":"STOCK","symbol":"META","name":"Meta Platforms",
         "priceId":"META","qty":2,"price":500.5,"currency":"USD","date":"2026-11-20",
         "usdPerEur":1.09,"fee":1.5},
        {"id":2,"side":"SELL","assetType":"GOLD","symbol":"XAU","priceId":"XAU",
         "qty":10,"price":3400,"currency":"EUR","date":"2026-11-21"}
    ])";
    std::vector<Trade> trades;
    std::string error;
    EXPECT_TRUE(parseTrades(json, trades, error));
    EXPECT_TRUE(trades.size() == 2);

    const Trade& a = trades[0];
    EXPECT_TRUE(a.id == 1 && a.side == Side::BUY && a.assetType == AssetType::STOCK);
    EXPECT_TRUE(a.symbol == "META" && a.priceId == "META" && a.date == "2026-11-20");
    EXPECT_TRUE(a.currency == Currency::USD);
    EXPECT_NEAR(a.qty, 2);
    EXPECT_NEAR(a.price, 500.5);
    EXPECT_NEAR(a.usdPerEur, 1.09);
    EXPECT_NEAR(a.fee, 1.5);

    const Trade& b = trades[1];
    EXPECT_TRUE(b.side == Side::SELL && b.assetType == AssetType::GOLD);
    EXPECT_TRUE(b.currency == Currency::EUR);
    EXPECT_NEAR(b.usdPerEur, 0);  // missing -> 0, fine for EUR trades
    EXPECT_NEAR(b.fee, 0);        // missing -> 0 (trades saved before fees existed)
}

static void test_parse_errors() {
    std::printf("test_parse_errors\n");
    std::vector<Trade> trades;
    std::string error;

    EXPECT_TRUE(parseTrades("[]", trades, error));
    EXPECT_TRUE(trades.empty());

    EXPECT_TRUE(!parseTrades("not json", trades, error));
    EXPECT_TRUE(error.find("invalid JSON") == 0);

    EXPECT_TRUE(!parseTrades(R"({"id":1})", trades, error));
    EXPECT_TRUE(error == "expected a JSON array of trades");

    const char* badSide = R"([{"id":7,"side":"HOLD","assetType":"STOCK","symbol":"A",
        "priceId":"A","qty":1,"price":1,"currency":"USD","date":"2026-01-01"}])";
    EXPECT_TRUE(!parseTrades(badSide, trades, error));
    EXPECT_TRUE(error == "trade #7: invalid side");

    const char* negativeFee = R"([{"id":8,"side":"BUY","assetType":"STOCK","symbol":"A",
        "priceId":"A","qty":1,"price":1,"currency":"EUR","date":"2026-01-01","fee":-2}])";
    EXPECT_TRUE(!parseTrades(negativeFee, trades, error));
    EXPECT_TRUE(error == "trade #8: fee can't be negative");
}

int main() {
    test_parse_valid_trades();
    test_parse_errors();
    return reportResults();
}
