// Desktop tests for the portfolio logic (no ESP32 needed).
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include "Portfolio.h"
#include "Units.h"

// Rate 1.25 USD per EUR keeps the math easy: USD / 1.25 = EUR.
static const double kRate = 1.25;

// The example from our discussion:
// buy 1 @ 50k, buy 1 @ 70k, sell 1 @ 80k, current price 75k.
static void test_average_cost_example() {
    std::printf("test_average_cost_example\n");
    Position btc("bitcoin", Currency::USD);
    btc.buy(1, 50000, kRate);
    btc.buy(1, 70000, kRate);
    EXPECT_NEAR(btc.avgBuyPrice(), 60000);
    EXPECT_NEAR(btc.avgBuyPriceEur(), 48000);
    EXPECT_NEAR(btc.quantity(), 2);

    btc.sell(1, 80000, kRate);
    EXPECT_NEAR(btc.realisedPnl(), 20000);
    EXPECT_NEAR(btc.realisedPnlEur(), 16000);
    EXPECT_NEAR(btc.avgBuyPrice(), 60000);  // selling doesn't change avg
    EXPECT_NEAR(btc.quantity(), 1);

    btc.setCurrentPrice(75000);
    EXPECT_NEAR(btc.invested(), 60000);
    EXPECT_NEAR(btc.investedEur(), 48000);
    EXPECT_NEAR(btc.marketValue(), 75000);
    EXPECT_NEAR(btc.unrealisedPnl(), 15000);
}

static void test_sell_everything_resets_position() {
    std::printf("test_sell_everything_resets_position\n");
    Position etf("VWCE.DE", Currency::EUR);  // EUR position: rate is ignored (0)
    etf.buy(0.3, 2000, 0);
    etf.sell(0.1, 2100, 0);
    etf.sell(0.2, 1900, 0);  // fractional quantities -> tests the epsilon logic
    EXPECT_NEAR(etf.quantity(), 0);
    EXPECT_NEAR(etf.avgBuyPrice(), 0);
    EXPECT_NEAR(etf.avgBuyPriceEur(), 0);
    EXPECT_NEAR(etf.realisedPnl(), 0.1 * 100 + 0.2 * -100);  // 10 - 20 = -10
    EXPECT_NEAR(etf.realisedPnlEur(), -10);

    etf.buy(1, 2500, 0);  // new buy starts from a clean average
    EXPECT_NEAR(etf.avgBuyPrice(), 2500);
}

static void test_invalid_trades_are_rejected() {
    std::printf("test_invalid_trades_are_rejected\n");
    Portfolio pf;
    EXPECT_TRUE(!pf.buy("AAPL", Currency::USD, 0, 100, kRate));
    EXPECT_TRUE(!pf.buy("AAPL", Currency::USD, 1, -5, kRate));
    EXPECT_TRUE(!pf.buy("AAPL", Currency::USD, 1, 100, 0));  // USD needs a rate
    EXPECT_TRUE(pf.find("AAPL") == nullptr);  // no empty position created

    EXPECT_TRUE(!pf.sell("AAPL", 1, 100, kRate));    // not held at all
    pf.buy("AAPL", Currency::USD, 2, 100, kRate);
    EXPECT_TRUE(!pf.sell("AAPL", 3, 100, kRate));    // selling more than we have
    EXPECT_NEAR(pf.find("AAPL")->quantity(), 2);
}

static void test_currency_mismatch_is_rejected() {
    std::printf("test_currency_mismatch_is_rejected\n");
    Portfolio pf;
    EXPECT_TRUE(pf.buy("VWCE.DE", Currency::EUR, 1, 100, 0));
    EXPECT_TRUE(!pf.buy("VWCE.DE", Currency::USD, 1, 100, kRate));
    EXPECT_NEAR(pf.find("VWCE.DE")->quantity(), 1);
}

// Mixed USD + EUR portfolio, FX rate never changes.
static void test_portfolio_totals_in_eur() {
    std::printf("test_portfolio_totals_in_eur\n");
    Portfolio pf;
    pf.buy("bitcoin", Currency::USD, 1, 50000, kRate);
    pf.buy("bitcoin", Currency::USD, 1, 70000, kRate);
    pf.sell("bitcoin", 1, 80000, kRate);            // realised +20000 USD, holds 1 @ 60000
    pf.buy("VWCE.DE", Currency::EUR, 10, 150, 0);   // holds 10 @ 150
    pf.sell("VWCE.DE", 4, 140, 0);                  // realised -40 EUR, holds 6 @ 150 = 900

    pf.setCurrentPrice("bitcoin", 75000);
    pf.setCurrentPrice("VWCE.DE", 200);

    EXPECT_TRUE(!pf.hasFxRate());
    EXPECT_TRUE(!pf.setEurUsdRate(0));
    EXPECT_TRUE(pf.setEurUsdRate(kRate));

    EXPECT_NEAR(pf.totalInvestedEur(), 60000 / kRate + 900);        // 48000 + 900
    EXPECT_NEAR(pf.totalValueEur(), 75000 / kRate + 1200);          // 60000 + 1200
    EXPECT_NEAR(pf.totalRealisedPnlEur(), 20000 / kRate - 40);      // 16000 - 40
    EXPECT_NEAR(pf.totalUnrealisedPnlEur(), 15000 / kRate + 300);   // 12000 + 300
}

// The META example from our discussion: the dollar gets stronger between
// buying and today, so the EUR gain is bigger than the USD gain.
static void test_fx_movement_unrealised() {
    std::printf("test_fx_movement_unrealised\n");
    Portfolio pf;
    pf.buy("META", Currency::USD, 10, 500, 1.25);   // 5000 USD = 4000 EUR
    pf.setCurrentPrice("META", 550);
    pf.setEurUsdRate(1.10);                          // today: 5500 USD = 5000 EUR

    const Position* meta = pf.find("META");
    EXPECT_NEAR(meta->unrealisedPnl(), 500);         // USD: only the stock move
    EXPECT_NEAR(meta->avgBuyPriceEur(), 400);
    EXPECT_NEAR(pf.totalInvestedEur(), 4000);
    EXPECT_NEAR(pf.totalValueEur(), 5000);
    EXPECT_NEAR(pf.totalUnrealisedPnlEur(), 1000);   // EUR: stock move + FX move
}

// Sell at the same USD price, but the rate moved -> EUR profit, zero USD profit.
static void test_fx_movement_realised() {
    std::printf("test_fx_movement_realised\n");
    Portfolio pf;
    pf.buy("META", Currency::USD, 10, 500, 1.25);    // cost 4000 EUR
    pf.sell("META", 10, 500, 1.00);                   // proceeds 5000 EUR
    const Position* meta = pf.find("META");
    EXPECT_NEAR(meta->realisedPnl(), 0);
    EXPECT_NEAR(meta->realisedPnlEur(), 1000);
    EXPECT_NEAR(pf.totalRealisedPnlEur(), 1000);
}

static void test_troy_ounce_conversion() {
    std::printf("test_troy_ounce_conversion\n");
    EXPECT_NEAR(pricePerGramFromTroyOunce(kGramsPerTroyOunce), 1.0);
    EXPECT_NEAR(pricePerGramFromTroyOunce(3110.34768), 100.0);
}

int main() {
    test_average_cost_example();
    test_sell_everything_resets_position();
    test_invalid_trades_are_rejected();
    test_currency_mismatch_is_rejected();
    test_portfolio_totals_in_eur();
    test_fx_movement_unrealised();
    test_fx_movement_realised();
    test_troy_ounce_conversion();
    return reportResults();
}
