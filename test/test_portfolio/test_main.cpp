// Desktop tests for the portfolio logic (no ESP32 needed).
//
// Build & run from the project root:
//   g++ -std=c++17 -Wall -Ilib/portfolio lib/portfolio/Portfolio.cpp test/test_portfolio/test_main.cpp -o build/test_portfolio
//   ./build/test_portfolio

#include <cmath>
#include <cstdio>

#include "Portfolio.h"
#include "Units.h"

static int g_failures = 0;

// Compares doubles with a small tolerance (floating point is not exact).
#define EXPECT_NEAR(actual, expected)                                          \
    do {                                                                       \
        double a_ = (actual), e_ = (expected);                                 \
        if (std::fabs(a_ - e_) > 1e-6) {                                       \
            std::printf("  FAIL %s:%d  %s = %.6f, expected %.6f\n", __FILE__,  \
                        __LINE__, #actual, a_, e_);                            \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

#define EXPECT_TRUE(cond)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

// The example from our discussion:
// buy 1 @ 50k, buy 1 @ 70k, sell 1 @ 80k, current price 75k.
static void test_average_cost_example() {
    std::printf("test_average_cost_example\n");
    Position btc("BTC", Currency::USD);
    btc.buy(1, 50000);
    btc.buy(1, 70000);
    EXPECT_NEAR(btc.avgBuyPrice(), 60000);
    EXPECT_NEAR(btc.quantity(), 2);

    btc.sell(1, 80000);
    EXPECT_NEAR(btc.realisedPnl(), 20000);
    EXPECT_NEAR(btc.avgBuyPrice(), 60000);  // selling doesn't change avg
    EXPECT_NEAR(btc.quantity(), 1);

    btc.setCurrentPrice(75000);
    EXPECT_NEAR(btc.invested(), 60000);
    EXPECT_NEAR(btc.marketValue(), 75000);
    EXPECT_NEAR(btc.unrealisedPnl(), 15000);
}

static void test_sell_everything_resets_position() {
    std::printf("test_sell_everything_resets_position\n");
    Position gold("XAU", Currency::USD);
    gold.buy(0.3, 2000);
    gold.sell(0.1, 2100);
    gold.sell(0.2, 1900);  // fractional quantities -> tests the epsilon logic
    EXPECT_NEAR(gold.quantity(), 0);
    EXPECT_NEAR(gold.avgBuyPrice(), 0);
    EXPECT_NEAR(gold.realisedPnl(), 0.1 * 100 + 0.2 * -100);  // 10 - 20 = -10

    gold.buy(1, 2500);  // new buy starts from a clean average
    EXPECT_NEAR(gold.avgBuyPrice(), 2500);
}

static void test_invalid_trades_are_rejected() {
    std::printf("test_invalid_trades_are_rejected\n");
    Portfolio pf;
    EXPECT_TRUE(!pf.buy("AAPL", Currency::USD, 0, 100));
    EXPECT_TRUE(!pf.buy("AAPL", Currency::USD, 1, -5));
    EXPECT_TRUE(pf.find("AAPL") == nullptr);  // no empty position created

    EXPECT_TRUE(!pf.sell("AAPL", 1, 100));    // not held at all
    pf.buy("AAPL", Currency::USD, 2, 100);
    EXPECT_TRUE(!pf.sell("AAPL", 3, 100));    // selling more than we have
    EXPECT_NEAR(pf.find("AAPL")->quantity(), 2);
}

static void test_currency_mismatch_is_rejected() {
    std::printf("test_currency_mismatch_is_rejected\n");
    Portfolio pf;
    EXPECT_TRUE(pf.buy("VWCE", Currency::EUR, 1, 100));
    EXPECT_TRUE(!pf.buy("VWCE", Currency::USD, 1, 100));
    EXPECT_NEAR(pf.find("VWCE")->quantity(), 1);
}

// Mixed USD + EUR portfolio, totals in EUR.
// Rate 1.25 USD per EUR keeps the math easy: USD / 1.25 = EUR.
static void test_portfolio_totals_in_eur() {
    std::printf("test_portfolio_totals_in_eur\n");
    Portfolio pf;
    pf.buy("BTC", Currency::USD, 1, 50000);
    pf.buy("BTC", Currency::USD, 1, 70000);
    pf.sell("BTC", 1, 80000);                 // realised +20000 USD, holds 1 @ 60000
    pf.buy("VWCE", Currency::EUR, 10, 150);   // holds 10 @ 150
    pf.sell("VWCE", 4, 140);                  // realised -40 EUR, holds 6 @ 150 = 900

    pf.setCurrentPrice("BTC", 75000);
    pf.setCurrentPrice("VWCE", 200);

    // Without an FX rate the USD positions can't be converted.
    EXPECT_TRUE(!pf.hasFxRate());
    EXPECT_TRUE(!pf.setEurUsdRate(0));
    EXPECT_TRUE(pf.setEurUsdRate(1.25));

    EXPECT_NEAR(pf.totalInvestedEur(), 60000 / 1.25 + 900);        // 48000 + 900
    EXPECT_NEAR(pf.totalValueEur(), 75000 / 1.25 + 1200);          // 60000 + 1200
    EXPECT_NEAR(pf.totalRealisedPnlEur(), 20000 / 1.25 - 40);      // 16000 - 40
    EXPECT_NEAR(pf.totalUnrealisedPnlEur(), 15000 / 1.25 + 300);   // 12000 + 300
}

// "Bought 10 grams at X per gram" - quantity in grams, price per gram.
static void test_gold_in_grams() {
    std::printf("test_gold_in_grams\n");
    EXPECT_NEAR(pricePerGramFromTroyOunce(kGramsPerTroyOunce), 1.0);

    Portfolio pf;
    pf.buy("XAU", Currency::USD, 10, 100);    // 10 g @ 100 USD/g = 1000 USD
    // API returns price per troy ounce; convert before feeding it in.
    double perOunce = 3420.0;
    double perGram = pricePerGramFromTroyOunce(perOunce);   // ~109.96 USD/g
    pf.setCurrentPrice("XAU", perGram);

    const Position* gold = pf.find("XAU");
    EXPECT_NEAR(gold->marketValue(), 10 * perOunce / 31.1034768);
    EXPECT_NEAR(gold->unrealisedPnl(), 10 * perGram - 1000);
}

int main() {
    test_average_cost_example();
    test_sell_everything_resets_position();
    test_invalid_trades_are_rejected();
    test_currency_mismatch_is_rejected();
    test_portfolio_totals_in_eur();
    test_gold_in_grams();

    if (g_failures == 0) {
        std::printf("\nALL TESTS PASSED\n");
        return 0;
    }
    std::printf("\n%d CHECK(S) FAILED\n", g_failures);
    return 1;
}
