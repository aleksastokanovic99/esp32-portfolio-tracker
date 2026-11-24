// Desktop tests for rebuilding the portfolio from the list of trades.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <string>

#include "Ledger.h"
#include "Units.h"

// Small helper to keep the test data readable.
static Trade makeTrade(int id, Side side, const char* priceId, double qty, double price,
                       const char* date, Currency currency = Currency::USD,
                       double usdPerEur = 1.25, AssetType type = AssetType::STOCK) {
    Trade t;
    t.id = id;
    t.side = side;
    t.assetType = type;
    t.symbol = priceId;
    t.priceId = priceId;
    t.qty = qty;
    t.price = price;
    t.currency = currency;
    t.date = date;
    t.usdPerEur = usdPerEur;
    return t;
}

static bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

// Trades are applied by DATE, not by the order they were entered.
static void test_replay_uses_date_order() {
    std::printf("test_replay_uses_date_order\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::SELL, "META", 1, 600, "2026-03-01"),  // entered first...
        makeTrade(2, Side::BUY,  "META", 2, 500, "2026-01-15"),  // ...but happened later
    };
    Portfolio pf;
    std::string error;
    EXPECT_TRUE(buildPortfolio(trades, pf, error));
    EXPECT_TRUE(error.empty());
    EXPECT_NEAR(pf.find("META")->quantity(), 1);
    EXPECT_NEAR(pf.find("META")->realisedPnl(), 100);
}

// FIFO "oldest" means oldest by trade DATE (then by id on the same day),
// not the order in which trades were typed in.
static void test_fifo_follows_trade_date() {
    std::printf("test_fifo_follows_trade_date\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY,  "META", 1, 300, "2026-02-01"),
        makeTrade(2, Side::BUY,  "META", 1, 100, "2026-01-01"),  // entered later, bought earlier
        makeTrade(3, Side::SELL, "META", 1, 400, "2026-03-01"),
        makeTrade(4, Side::BUY,  "META", 1, 200, "2026-04-01"),  // same day: #4 before #5
        makeTrade(5, Side::BUY,  "META", 1, 250, "2026-04-01"),
        makeTrade(6, Side::SELL, "META", 2, 400, "2026-05-01"),
    };
    Portfolio pf;
    std::string error;
    EXPECT_TRUE(buildPortfolio(trades, pf, error));
    const Position* meta = pf.find("META");
    // #3 sells the 100 lot (#2): +300. #6 sells the 300 lot (#1) and the
    // 200 lot (#4): +100 + 200. Only the 250 lot (#5) is left.
    EXPECT_NEAR(meta->realisedPnl(), 300 + 100 + 200);
    EXPECT_NEAR(meta->quantity(), 1);
    EXPECT_NEAR(meta->avgBuyPrice(), 250);
}

static void test_gold_price_per_ounce() {
    std::printf("test_gold_price_per_ounce\n");
    // 10 g bought at 3110.34768 USD/oz = exactly 100 USD/g -> 1000 USD.
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY, "XAU", 10, 3110.34768, "2026-02-01",
                  Currency::USD, 1.25, AssetType::GOLD),
    };
    Portfolio pf;
    std::string error;
    EXPECT_TRUE(buildPortfolio(trades, pf, error));
    const Position* gold = pf.find("XAU");
    EXPECT_NEAR(gold->avgBuyPrice(), 100);   // per gram
    EXPECT_NEAR(gold->invested(), 1000);
    EXPECT_NEAR(gold->investedEur(), 800);
}

static void test_selling_too_much_fails_with_message() {
    std::printf("test_selling_too_much_fails_with_message\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY,  "META", 2, 500, "2026-01-15"),
        makeTrade(2, Side::SELL, "META", 3, 600, "2026-03-01"),
    };
    Portfolio pf;
    std::string error;
    EXPECT_TRUE(!buildPortfolio(trades, pf, error));
    EXPECT_TRUE(contains(error, "trade #2"));
    EXPECT_TRUE(contains(error, "only 2 held"));
}

static void test_missing_fx_rate_fails() {
    std::printf("test_missing_fx_rate_fails\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY, "META", 1, 500, "2026-01-15", Currency::USD, 0),
    };
    Portfolio pf;
    std::string error;
    EXPECT_TRUE(!buildPortfolio(trades, pf, error));
    EXPECT_TRUE(contains(error, "EUR/USD rate"));

    // EUR trades don't need a rate.
    std::vector<Trade> eur = {
        makeTrade(1, Side::BUY, "VWCE.DE", 1, 150, "2026-01-15", Currency::EUR, 0),
    };
    Portfolio pf2;
    EXPECT_TRUE(buildPortfolio(eur, pf2, error));
}

// Deleting a trade = rebuilding without it, as if it never happened.
static void test_delete_recalculates() {
    std::printf("test_delete_recalculates\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY, "META", 1, 400, "2026-01-10"),
        makeTrade(2, Side::BUY, "META", 1, 600, "2026-01-20"),
    };
    std::string error;
    EXPECT_TRUE(canDeleteTrade(trades, 1, error));

    trades.erase(trades.begin());  // delete trade #1
    Portfolio pf;
    EXPECT_TRUE(buildPortfolio(trades, pf, error));
    EXPECT_NEAR(pf.find("META")->avgBuyPrice(), 600);  // was 500 with both buys
    EXPECT_NEAR(pf.find("META")->quantity(), 1);
}

static void test_delete_rejected_when_later_sell_depends_on_it() {
    std::printf("test_delete_rejected_when_later_sell_depends_on_it\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY,  "META", 2, 500, "2026-01-15"),
        makeTrade(2, Side::SELL, "META", 1, 600, "2026-03-01"),
    };
    std::string error;
    EXPECT_TRUE(!canDeleteTrade(trades, 1, error));     // the sell needs this buy
    EXPECT_TRUE(contains(error, "can't delete"));
    EXPECT_TRUE(canDeleteTrade(trades, 2, error));      // deleting the sell is fine
    EXPECT_TRUE(!canDeleteTrade(trades, 99, error));    // unknown id
    EXPECT_TRUE(error == "trade not found");
}

static void test_add_backdated_sell_is_rejected() {
    std::printf("test_add_backdated_sell_is_rejected\n");
    std::vector<Trade> trades = {
        makeTrade(1, Side::BUY, "META", 2, 500, "2026-03-01"),
    };
    std::string error;
    // Selling in February, before the March buy -> nothing held yet.
    EXPECT_TRUE(!canAddTrade(trades, makeTrade(2, Side::SELL, "META", 1, 550, "2026-02-01"), error));
    EXPECT_TRUE(canAddTrade(trades, makeTrade(2, Side::SELL, "META", 1, 550, "2026-04-01"), error));
}

int main() {
    test_replay_uses_date_order();
    test_fifo_follows_trade_date();
    test_gold_price_per_ounce();
    test_selling_too_much_fails_with_message();
    test_missing_fx_rate_fails();
    test_delete_recalculates();
    test_delete_rejected_when_later_sell_depends_on_it();
    test_add_backdated_sell_is_rejected();
    return reportResults();
}
