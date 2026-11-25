// Desktop tests for reading trades from JSON.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <string>

#include "SettingsJson.h"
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

static void test_parse_rejects_bad_values() {
    std::printf("test_parse_rejects_bad_values\n");
    std::vector<Trade> trades;
    std::string error;
    auto one = [](const char* fields) {
        return std::string(R"([{"id":3,"side":"BUY","assetType":"STOCK","symbol":"A",)"
                           R"("priceId":"A","currency":"EUR",)") + fields + "}]";
    };
    EXPECT_TRUE(!parseTrades(one(R"("qty":0,"price":1,"date":"2026-01-01")").c_str(), trades, error));
    EXPECT_TRUE(error == "trade #3: qty must be > 0");
    EXPECT_TRUE(!parseTrades(one(R"("qty":1,"price":-5,"date":"2026-01-01")").c_str(), trades, error));
    EXPECT_TRUE(error == "trade #3: price must be > 0");
    EXPECT_TRUE(!parseTrades(one(R"("qty":1,"price":1,"date":"2026-13-01")").c_str(), trades, error));
    EXPECT_TRUE(error == "trade #3: date must be YYYY-MM-DD");
    EXPECT_TRUE(!parseTrades(one(R"("qty":1,"price":1,"date":"01.01.2026")").c_str(), trades, error));
    EXPECT_TRUE(error == "trade #3: date must be YYYY-MM-DD");
}

// What the phone sends: no id, no usdPerEur (the board adds both).
static void test_parse_new_trade() {
    std::printf("test_parse_new_trade\n");
    Trade t;
    std::string error;
    const char* json = R"({"id":99,"side":"SELL","assetType":"CRYPTO","symbol":"BTC",
        "name":"Bitcoin","priceId":"bitcoin","qty":0.05,"price":61193.12,"currency":"USD",
        "date":"2026-11-24","fee":2,"usdPerEur":5})";
    EXPECT_TRUE(parseNewTrade(json, t, error));
    EXPECT_TRUE(t.id == 0);            // the client doesn't choose the id
    EXPECT_NEAR(t.usdPerEur, 0);       // nor the exchange rate
    EXPECT_TRUE(t.side == Side::SELL && t.assetType == AssetType::CRYPTO);
    EXPECT_NEAR(t.price, 61193.12);
    EXPECT_NEAR(t.fee, 2);

    EXPECT_TRUE(!parseNewTrade("[]", t, error));
    EXPECT_TRUE(error == "expected a trade object");
    EXPECT_TRUE(!parseNewTrade("{", t, error));
    EXPECT_TRUE(error.find("invalid JSON") == 0);
    EXPECT_TRUE(!parseNewTrade(R"({"side":"BUY","assetType":"STOCK","symbol":"A",
        "priceId":"A","qty":1,"price":1,"currency":"GBP","date":"2026-01-01"})", t, error));
    EXPECT_TRUE(error == "invalid currency");

    std::string longName(150, 'x');
    std::string tooLong = R"({"side":"BUY","assetType":"STOCK","symbol":"A","priceId":"A",)"
                          R"("qty":1,"price":1,"currency":"EUR","date":"2026-01-01","name":")" +
                          longName + "\"}";
    EXPECT_TRUE(!parseNewTrade(tooLong.c_str(), t, error));
    EXPECT_TRUE(error == "symbol, priceId or name is too long");
}

// serializeTrades -> parseTrades gives back the same trades, and saving
// again writes the same text (numbers never drift: 61193.12 stays 61193.12).
static void test_serialize_round_trip() {
    std::printf("test_serialize_round_trip\n");
    const char* json = R"([
        {"id":1,"side":"BUY","assetType":"CRYPTO","symbol":"BTC","name":"Bitcoin",
         "priceId":"bitcoin","qty":0.0123,"price":61193.12,"currency":"USD",
         "date":"2026-11-20","usdPerEur":1.0832,"fee":1.5},
        {"id":4,"side":"SELL","assetType":"GOLD","symbol":"XAU","name":"Gold \"oz\"",
         "priceId":"XAU","qty":10,"price":3400,"currency":"EUR","date":"2026-11-21"}
    ])";
    std::vector<Trade> first, second;
    std::string error;
    EXPECT_TRUE(parseTrades(json, first, error));
    std::string saved = serializeTrades(first);
    EXPECT_TRUE(parseTrades(saved.c_str(), second, error));
    EXPECT_TRUE(second.size() == 2);

    const Trade& a = second[0];
    EXPECT_TRUE(a.id == 1 && a.priceId == "bitcoin" && a.name == "Bitcoin");
    EXPECT_NEAR(a.price, 61193.12);
    EXPECT_NEAR(a.qty, 0.0123);
    EXPECT_NEAR(a.usdPerEur, 1.0832);
    EXPECT_NEAR(a.fee, 1.5);
    const Trade& b = second[1];
    EXPECT_TRUE(b.id == 4 && b.side == Side::SELL && b.assetType == AssetType::GOLD);
    EXPECT_TRUE(b.name == "Gold \"oz\"");  // quotes are escaped and come back
    EXPECT_TRUE(b.currency == Currency::EUR && b.date == "2026-11-21");
    // EUR trades don't need a rate, so none is written.
    EXPECT_TRUE(saved.find("usdPerEur") == saved.rfind("usdPerEur"));

    EXPECT_TRUE(serializeTrades(second) == saved);
    EXPECT_TRUE(saved.find("\"price\":61193.12,") != std::string::npos);

    EXPECT_TRUE(serializeTrades({}) == "[]");
    EXPECT_TRUE(tradeToJson(a).find("\"price\":61193.12") != std::string::npos);
}

static void test_next_trade_id() {
    std::printf("test_next_trade_id\n");
    std::vector<Trade> trades;
    EXPECT_TRUE(nextTradeId(trades) == 1);
    Trade t;
    t.id = 7;
    trades.push_back(t);
    t.id = 3;
    trades.push_back(t);
    EXPECT_TRUE(nextTradeId(trades) == 8);
}

static void test_parse_import() {
    std::printf("test_parse_import\n");
    std::vector<Trade> trades;
    std::string error;
    auto trade = [](int id, const char* side, double qty, const char* date) {
        return std::string(R"({"id":)") + std::to_string(id) + R"(,"side":")" + side +
               R"(","assetType":"STOCK","symbol":"META","priceId":"META","qty":)" +
               std::to_string(qty) + R"(,"price":500,"currency":"USD","date":")" + date +
               R"(","usdPerEur":1.1})";
    };
    std::string ok = "[" + trade(1, "BUY", 2, "2026-01-10") + "," +
                     trade(5, "SELL", 1, "2026-02-10") + "]";
    EXPECT_TRUE(parseImport(ok.c_str(), trades, error));
    EXPECT_TRUE(trades.size() == 2 && trades[1].id == 5);

    // An import is checked as a whole before anything is replaced.
    std::vector<Trade> before = trades;
    std::string oversell = "[" + trade(1, "BUY", 1, "2026-01-10") + "," +
                           trade(2, "SELL", 3, "2026-02-10") + "]";
    EXPECT_TRUE(!parseImport(oversell.c_str(), trades, error));
    EXPECT_TRUE(error.find("not enough quantity") != std::string::npos);
    EXPECT_TRUE(trades.size() == before.size());  // untouched

    std::string duplicate = "[" + trade(3, "BUY", 1, "2026-01-10") + "," +
                            trade(3, "BUY", 1, "2026-01-11") + "]";
    EXPECT_TRUE(!parseImport(duplicate.c_str(), trades, error));
    EXPECT_TRUE(error == "trade id 3 is used twice");

    std::string noId = "[" + trade(0, "BUY", 1, "2026-01-10") + "]";
    EXPECT_TRUE(!parseImport(noId.c_str(), trades, error));
    EXPECT_TRUE(error == "every trade needs an id > 0");

    EXPECT_TRUE(parseImport("[]", trades, error));  // importing "nothing" clears all
    EXPECT_TRUE(trades.empty());
}

static void test_settings() {
    std::printf("test_settings\n");
    Settings s;
    std::string error;
    EXPECT_TRUE(!s.hideAmounts);
    EXPECT_TRUE(settingsToJson(s) == R"({"hideAmounts":false})");

    EXPECT_TRUE(parseSettings(R"({"hideAmounts":true})", s, error));
    EXPECT_TRUE(s.hideAmounts);
    EXPECT_TRUE(settingsToJson(s) == R"({"hideAmounts":true})");

    // Missing field keeps the current value; unknown fields are ignored.
    EXPECT_TRUE(parseSettings(R"({"theme":"dark"})", s, error));
    EXPECT_TRUE(s.hideAmounts);

    EXPECT_TRUE(!parseSettings(R"({"hideAmounts":"yes"})", s, error));
    EXPECT_TRUE(error == "hideAmounts must be true or false");
    EXPECT_TRUE(!parseSettings("[true]", s, error));
    EXPECT_TRUE(!parseSettings("{", s, error));
    EXPECT_TRUE(s.hideAmounts);  // untouched after errors
}

int main() {
    test_parse_import();
    test_settings();
    test_parse_valid_trades();
    test_parse_errors();
    test_parse_rejects_bad_values();
    test_parse_new_trade();
    test_serialize_round_trip();
    test_next_trade_id();
    return reportResults();
}
