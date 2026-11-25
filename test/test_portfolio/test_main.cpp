// Desktop tests for the portfolio logic (no ESP32 needed).
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include "Portfolio.h"
#include "Units.h"

// Rate 1.25 USD per EUR keeps the math easy: USD / 1.25 = EUR.
static const double kRate = 1.25;

// buy 1 @ 50k, buy 1 @ 70k, sell 1 @ 80k, current price 75k.
// FIFO: the sale consumes the OLDEST lot (the one bought at 50k).
static void test_fifo_basic_example() {
    std::printf("test_fifo_basic_example\n");
    Position btc("bitcoin", Currency::USD);
    btc.buy(1, 50000, kRate);
    btc.buy(1, 70000, kRate);
    EXPECT_NEAR(btc.avgBuyPrice(), 60000);
    EXPECT_NEAR(btc.avgBuyPriceEur(), 48000);
    EXPECT_NEAR(btc.quantity(), 2);
    EXPECT_TRUE(btc.lots().size() == 2);

    btc.sell(1, 80000, kRate);
    EXPECT_NEAR(btc.realisedPnl(), 30000);     // 80k - 50k (oldest lot)
    EXPECT_NEAR(btc.realisedPnlEur(), 24000);
    EXPECT_NEAR(btc.realisedCost(), 50000);    // cost of the sold (oldest) lot
    EXPECT_NEAR(btc.realisedCostEur(), 40000);
    EXPECT_NEAR(btc.avgBuyPrice(), 70000);     // only the 70k lot is left
    EXPECT_NEAR(btc.quantity(), 1);
    EXPECT_TRUE(btc.lots().size() == 1);

    btc.setCurrentPrice(75000);
    EXPECT_NEAR(btc.invested(), 70000);
    EXPECT_NEAR(btc.investedEur(), 56000);
    EXPECT_NEAR(btc.marketValue(), 75000);
    EXPECT_NEAR(btc.unrealisedPnl(), 5000);
}

// One sale that eats a whole lot and part of the next one, with every lot
// bought at a different EUR/USD rate.
static void test_fifo_sell_across_lots() {
    std::printf("test_fifo_sell_across_lots\n");
    Position meta("META", Currency::USD);
    meta.buy(2, 100, 1.25);   // lot A: 100 USD =  80 EUR
    meta.buy(3, 200, 1.00);   // lot B: 200 USD = 200 EUR
    meta.buy(1, 300, 1.50);   // lot C: 300 USD = 200 EUR

    meta.sell(4, 250, 1.25);  // 250 USD = 200 EUR: all of A + 2 of B
    EXPECT_NEAR(meta.realisedPnl(), (250 - 100) * 2 + (250 - 200) * 2);  // 400
    EXPECT_NEAR(meta.realisedPnlEur(), (200 - 80) * 2 + (200 - 200) * 2);  // 240
    EXPECT_NEAR(meta.realisedCost(), 100 * 2 + 200 * 2);                   // 600
    EXPECT_NEAR(meta.realisedCostEur(), 80 * 2 + 200 * 2);                 // 560

    // Left: 1 of B and all of C.
    EXPECT_TRUE(meta.lots().size() == 2);
    EXPECT_NEAR(meta.lots()[0].qty, 1);
    EXPECT_NEAR(meta.lots()[0].price, 200);
    EXPECT_NEAR(meta.quantity(), 2);
    EXPECT_NEAR(meta.invested(), 500);
    EXPECT_NEAR(meta.avgBuyPrice(), 250);
    EXPECT_NEAR(meta.investedEur(), 400);
    EXPECT_NEAR(meta.avgBuyPriceEur(), 200);
}

// Realised % = realised PnL / cost of the sold lots (not of everything bought).
// Buy 2 @ 500, buy 1 @ 650, sell 1 @ 700: FIFO sells a 500 lot -> +200 on 500 = +40%.
static void test_realised_percent_base() {
    std::printf("test_realised_percent_base\n");
    Position meta("META", Currency::EUR);
    meta.buy(2, 500, 0);
    meta.buy(1, 650, 0);
    meta.sell(1, 700, 0);
    EXPECT_NEAR(meta.realisedPnl(), 200);
    EXPECT_NEAR(meta.realisedCost(), 500);
    EXPECT_NEAR(meta.realisedPnl() / meta.realisedCost() * 100, 40);
    EXPECT_NEAR(meta.invested(), 1150);  // the unsold lots are not part of the base
}

// Real case: IBKR shows avg 113.84 for VUAA because it includes commissions.
// Two buys still held, 9.02 EUR of fees in total.
static void test_buy_fee_is_part_of_cost() {
    std::printf("test_buy_fee_is_part_of_cost\n");
    Position vuaa("VUAA.MI", Currency::EUR);
    vuaa.buy(1, 112.9294, 0, 4.50);
    vuaa.buy(5, 112.21798, 0, 4.52);
    EXPECT_NEAR(vuaa.lots()[1].price, 112.21798 + 4.52 / 5);   // fee spread over the lot
    EXPECT_NEAR(vuaa.invested(), 112.9294 + 5 * 112.21798 + 9.02);
    EXPECT_NEAR(vuaa.avgBuyPrice(), (112.9294 + 5 * 112.21798 + 9.02) / 6);  // 113.84
}

// A sell's commission reduces the realised PnL; the buy's raised the cost.
static void test_sell_fee_reduces_realised() {
    std::printf("test_sell_fee_reduces_realised\n");
    Position etf("VWCE.DE", Currency::EUR);
    etf.buy(2, 100, 0, 2);   // lot cost 101 per share
    etf.sell(2, 120, 0, 3);
    EXPECT_NEAR(etf.realisedPnl(), (120 - 101) * 2 - 3);  // 35
    EXPECT_NEAR(etf.realisedCost(), 202);
    EXPECT_NEAR(etf.realisedPnlEur(), 35);
}

// USD fees are converted to EUR at the rate of their own trade date.
static void test_usd_fees_in_eur() {
    std::printf("test_usd_fees_in_eur\n");
    Position meta("META", Currency::USD);
    meta.buy(1, 100, 1.25, 5);    // cost 105 USD = 84 EUR
    meta.sell(1, 125, 1.00, 2.5); // proceeds 125 USD = 125 EUR, fee 2.5 EUR
    EXPECT_NEAR(meta.realisedPnl(), (125 - 105) - 2.5);   // 17.5 USD
    EXPECT_NEAR(meta.realisedPnlEur(), (125 - 84) - 2.5); // 38.5 EUR
}

static void test_negative_fee_is_rejected() {
    std::printf("test_negative_fee_is_rejected\n");
    Position p("AAPL", Currency::USD);
    EXPECT_TRUE(!p.buy(1, 100, 1.25, -1));
    EXPECT_TRUE(p.lots().empty());
    EXPECT_TRUE(p.buy(1, 100, 1.25, 0));
    EXPECT_TRUE(!p.sell(1, 100, 1.25, -1));
    EXPECT_NEAR(p.quantity(), 1);
}

// Without a price, value = cost, so unrealised PnL is 0.
static void test_no_price_valued_at_cost() {
    std::printf("test_no_price_valued_at_cost\n");
    Position aapl("AAPL", Currency::USD);
    aapl.buy(2, 100, kRate);
    aapl.buy(1, 160, kRate);
    EXPECT_TRUE(!aapl.hasCurrentPrice());
    EXPECT_NEAR(aapl.marketValue(), 360);
    EXPECT_NEAR(aapl.unrealisedPnl(), 0);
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
    EXPECT_TRUE(etf.lots().empty());  // rounding leftovers are dropped
    EXPECT_NEAR(etf.realisedPnl(), 0.1 * 100 + 0.2 * -100);  // 10 - 20 = -10
    EXPECT_NEAR(etf.realisedPnlEur(), -10);
    EXPECT_NEAR(etf.realisedCost(), 0.3 * 2000);  // everything was sold

    etf.buy(1, 2500, 0);  // new buy starts a fresh lot list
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
    pf.sell("bitcoin", 1, 80000, kRate);            // FIFO: realised +30000 USD, holds 1 @ 70000
    pf.buy("VWCE.DE", Currency::EUR, 10, 150, 0);   // holds 10 @ 150
    pf.sell("VWCE.DE", 4, 140, 0);                  // realised -40 EUR, holds 6 @ 150 = 900

    pf.setCurrentPrice("bitcoin", 75000);
    pf.setCurrentPrice("VWCE.DE", 200);

    EXPECT_TRUE(!pf.hasFxRate());
    EXPECT_TRUE(!pf.setEurUsdRate(0));
    EXPECT_TRUE(pf.setEurUsdRate(kRate));

    EXPECT_NEAR(pf.totalInvestedEur(), 70000 / kRate + 900);        // 56000 + 900
    EXPECT_NEAR(pf.totalValueEur(), 75000 / kRate + 1200);          // 60000 + 1200
    EXPECT_NEAR(pf.totalRealisedPnlEur(), 30000 / kRate - 40);      // 24000 - 40
    EXPECT_NEAR(pf.totalRealisedCostEur(), 50000 / kRate + 4 * 150); // 40000 + 600
    EXPECT_NEAR(pf.totalUnrealisedPnlEur(), 5000 / kRate + 300);    // 4000 + 300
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
    test_fifo_basic_example();
    test_fifo_sell_across_lots();
    test_realised_percent_base();
    test_buy_fee_is_part_of_cost();
    test_sell_fee_reduces_realised();
    test_usd_fees_in_eur();
    test_negative_fee_is_rejected();
    test_no_price_valued_at_cost();
    test_sell_everything_resets_position();
    test_invalid_trades_are_rejected();
    test_currency_mismatch_is_rejected();
    test_portfolio_totals_in_eur();
    test_fx_movement_unrealised();
    test_fx_movement_realised();
    test_troy_ounce_conversion();
    return reportResults();
}
