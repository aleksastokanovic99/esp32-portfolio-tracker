// Desktop tests for the REST API JSON responses.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <ArduinoJson.h>

#include <string>

#include "ApiJson.h"
#include "Units.h"

static void test_portfolio_json() {
    std::printf("test_portfolio_json\n");
    Portfolio pf;
    pf.buy("META", Currency::USD, 2, 500, 1.25);
    pf.sell("META", 1, 600, 1.25);                                  // realised +100 USD
    pf.buy("XAU", Currency::USD, 10, pricePerGramFromTroyOunce(2800), 1.25);
    pf.setCurrentPrice("META", 550);
    pf.setCurrentPrice("XAU", pricePerGramFromTroyOunce(3080));
    pf.setEurUsdRate(1.25);
    std::map<std::string, AssetInfo> assets = {
        {"META", {"META", "Meta Platforms", AssetType::STOCK}},
        {"XAU", {"XAU", "Gold", AssetType::GOLD}},
    };

    std::string json = portfolioToJson(pf, assets, 1.25);
    JsonDocument doc;
    EXPECT_TRUE(!deserializeJson(doc, json));
    EXPECT_TRUE(doc["ok"] == true);
    EXPECT_NEAR(doc["usdPerEur"].as<double>(), 1.25);
    EXPECT_NEAR(doc["totals"]["realisedPnlEur"].as<double>(), 100 / 1.25);
    EXPECT_NEAR(doc["totals"]["realisedCostEur"].as<double>(), 500 / 1.25);
    EXPECT_TRUE(doc["positions"].size() == 2);

    JsonObject meta = doc["positions"][0];
    EXPECT_TRUE(std::string(meta["symbol"] | "") == "META");
    EXPECT_TRUE(std::string(meta["currency"] | "") == "USD");
    EXPECT_TRUE(meta["open"] == true);
    EXPECT_NEAR(meta["quantity"].as<double>(), 1);
    EXPECT_NEAR(meta["unrealisedPnl"].as<double>(), 50);

    JsonObject gold = doc["positions"][1];
    EXPECT_TRUE(std::string(gold["assetType"] | "") == "GOLD");
    EXPECT_NEAR(gold["avgBuyPrice"].as<double>(), 2800);   // per troy ounce, not per gram
    EXPECT_NEAR(gold["currentPrice"].as<double>(), 3080);
    EXPECT_NEAR(gold["quantity"].as<double>(), 10);        // grams
}

static void test_error_json_is_escaped() {
    std::printf("test_error_json_is_escaped\n");
    std::string json = errorJson("bad \"quote\"");
    JsonDocument doc;
    EXPECT_TRUE(!deserializeJson(doc, json));
    EXPECT_TRUE(doc["ok"] == false);
    EXPECT_TRUE(std::string(doc["error"] | "") == "bad \"quote\"");
}

int main() {
    test_portfolio_json();
    test_error_json_is_escaped();
    return reportResults();
}
