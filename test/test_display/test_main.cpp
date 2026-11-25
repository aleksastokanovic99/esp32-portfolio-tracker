// Desktop tests for the text of the display's position pages.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <map>
#include <string>

#include "PositionList.h"
#include "Units.h"

static std::map<std::string, AssetInfo> assets() {
    return {
        {"META", {"META", "Meta Platforms", AssetType::STOCK}},
        {"VUAA.MI", {"VUAA.MI", "Vanguard S&P 500", AssetType::STOCK}},
        {"bitcoin", {"BTC", "Bitcoin", AssetType::CRYPTO}},
        {"XAU", {"XAU", "Gold", AssetType::GOLD}},
    };
}

static void test_sorted_by_percent_in_own_currency() {
    std::printf("test_sorted_by_percent_in_own_currency\n");
    Portfolio pf;
    pf.buy("META", Currency::USD, 2, 550, 1.25);     // +9.09%
    pf.buy("VUAA.MI", Currency::EUR, 6, 113.84, 0);  // +10.07%
    pf.buy("bitcoin", Currency::USD, 0.015, 90000, 1.25);  // -35%
    pf.setCurrentPrice("META", 600);
    pf.setCurrentPrice("VUAA.MI", 125.31);
    pf.setCurrentPrice("bitcoin", 58500);

    std::vector<PositionLine> lines = buildPositionLines(pf, assets());
    EXPECT_TRUE(lines.size() == 3);
    EXPECT_TRUE(lines[0].symbol == "VUAA.MI");
    EXPECT_TRUE(lines[1].symbol == "META");
    EXPECT_TRUE(lines[2].symbol == "BTC");  // symbol from the trades, not the CoinGecko id

    EXPECT_TRUE(lines[1].detail == "2 @ 550.00 > 600.00");
    EXPECT_TRUE(lines[1].percent == "+9%");
    EXPECT_TRUE(lines[1].amount == "+100 USD");   // USD position stays in USD
    EXPECT_TRUE(lines[1].tone == Tone::GAIN);

    EXPECT_TRUE(lines[0].amount == "+69 EUR");
    EXPECT_TRUE(lines[2].detail == "0.015 @ 90,000 > 58,500");
    EXPECT_TRUE(lines[2].percent == "-35%");
    EXPECT_TRUE(lines[2].tone == Tone::LOSS);
}

static void test_gold_in_grams_and_ounces() {
    std::printf("test_gold_in_grams_and_ounces\n");
    Portfolio pf;
    // Held per gram internally; the market and the display use troy ounces.
    pf.buy("XAU", Currency::USD, 10, pricePerGramFromTroyOunce(2800), 1.25);
    pf.setCurrentPrice("XAU", pricePerGramFromTroyOunce(3080));
    std::vector<PositionLine> lines = buildPositionLines(pf, assets());
    EXPECT_TRUE(lines.size() == 1);
    EXPECT_TRUE(lines[0].detail == "10 g @ 2,800 > 3,080");
    EXPECT_TRUE(lines[0].percent == "+10%");
}

static void test_closed_and_unpriced_positions() {
    std::printf("test_closed_and_unpriced_positions\n");
    Portfolio pf;
    pf.buy("META", Currency::USD, 1, 500, 1.25);
    pf.sell("META", 1, 600, 1.25);                   // closed -> not listed
    pf.buy("VUAA.MI", Currency::EUR, 1, 100, 0);     // no price -> last
    pf.buy("bitcoin", Currency::USD, 1, 100, 1.25);
    pf.setCurrentPrice("bitcoin", 90);               // -10%, still before "no price"

    std::vector<PositionLine> lines = buildPositionLines(pf, assets());
    EXPECT_TRUE(lines.size() == 2);
    EXPECT_TRUE(lines[0].symbol == "BTC");
    EXPECT_TRUE(lines[1].symbol == "VUAA.MI");
    EXPECT_TRUE(lines[1].tone == Tone::NO_PRICE);
    EXPECT_TRUE(lines[1].amount == "no price");
    EXPECT_TRUE(lines[1].percent.empty());
    EXPECT_TRUE(lines[1].detail == "1 @ 100.00 > --");
}

static void test_tiny_change_is_neutral() {
    std::printf("test_tiny_change_is_neutral\n");
    Portfolio pf;
    pf.buy("VUAA.MI", Currency::EUR, 1, 100, 0);
    pf.setCurrentPrice("VUAA.MI", 100.2);  // +0.2 EUR, +0.2% -> shown as "0" and "0%"
    std::vector<PositionLine> lines = buildPositionLines(pf, assets());
    EXPECT_TRUE(lines[0].amount == "0 EUR");
    EXPECT_TRUE(lines[0].tone == Tone::NEUTRAL);
}

// "Hide" on the phone: quantity and amount masked, prices and % stay.
static void test_hidden_amounts() {
    std::printf("test_hidden_amounts\n");
    Portfolio pf;
    pf.buy("XAU", Currency::USD, 10, pricePerGramFromTroyOunce(2800), 1.25);
    pf.setCurrentPrice("XAU", pricePerGramFromTroyOunce(3080));
    std::vector<PositionLine> lines = buildPositionLines(pf, assets(), true);
    EXPECT_TRUE(lines.size() == 1);
    EXPECT_TRUE(lines[0].detail == "**** g @ 2,800 > 3,080");
    EXPECT_TRUE(lines[0].amount == "****");
    EXPECT_TRUE(lines[0].percent == "+10%");
    EXPECT_TRUE(lines[0].tone == Tone::GAIN);
}

int main() {
    test_hidden_amounts();
    test_sorted_by_percent_in_own_currency();
    test_gold_in_grams_and_ounces();
    test_closed_and_unpriced_positions();
    test_tiny_change_is_neutral();
    return reportResults();
}
