// Desktop tests for the symbol search (GET /api/search).
// The JSON samples are real responses captured with curl on 2026-11-25,
// shortened (fewer results, unused fields removed).
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <string>

#include "SymbolSearch.h"

static void test_yahoo_keeps_stocks_and_etfs() {
    std::printf("test_yahoo_keeps_stocks_and_etfs\n");
    const char* json = R"({"explains":[],"count":4,"quotes":[
        {"exchange":"NYQ","shortname":"Gold.com, Inc.","quoteType":"EQUITY","symbol":"GOLD",
         "score":1.29035E7,"longname":"Gold.com, Inc.","exchDisp":"NYSE"},
        {"exchange":"CMX","shortname":"Micro Gold Futures,Dec-2026","quoteType":"FUTURE",
         "symbol":"MGC=F","exchDisp":"New York Commodity Exchange"},
        {"exchange":"PCX","shortname":"SPDR Gold Shares","quoteType":"ETF","symbol":"GLD",
         "longname":"SPDR Gold Shares","exchDisp":"NYSEArca"},
        {"exchange":"DUS","shortname":"Vanguard FTSE All-World U.ETF R","quoteType":"ETF",
         "symbol":"VWCE.DU","exchDisp":"Dusseldorf Stock Exchange"}
    ],"news":[],"nav":[],"lists":[],"totalTime":21})";
    std::vector<SymbolMatch> m;
    EXPECT_TRUE(parseYahooSearch(json, m));
    EXPECT_TRUE(m.size() == 3);  // the future is dropped
    EXPECT_TRUE(m[0].symbol == "GOLD" && m[0].priceId == "GOLD" && m[0].exchange == "NYSE");
    EXPECT_TRUE(m[1].symbol == "GLD" && m[1].name == "SPDR Gold Shares");
    // No longname -> shortname.
    EXPECT_TRUE(m[2].name == "Vanguard FTSE All-World U.ETF R");
}

static void test_yahoo_errors() {
    std::printf("test_yahoo_errors\n");
    std::vector<SymbolMatch> m(1);
    EXPECT_TRUE(parseYahooSearch(R"({"count":0,"quotes":[]})", m));
    EXPECT_TRUE(m.empty());  // nothing found is a valid answer

    m.resize(1);
    EXPECT_TRUE(!parseYahooSearch(R"({"finance":{"error":{"code":"Bad Request"}}})", m));
    EXPECT_TRUE(!parseYahooSearch("Too Many Requests", m));
    EXPECT_TRUE(m.size() == 1);  // untouched on failure
}

static void test_coingecko_search() {
    std::printf("test_coingecko_search\n");
    // 9 coins, so the limit of 8 can be checked.
    std::string coins;
    for (int i = 1; i <= 8; i++) {
        coins += R"({"id":"coin-)" + std::to_string(i) + R"(","name":"Coin )" +
                 std::to_string(i) + R"(","api_symbol":"x","symbol":"C)" + std::to_string(i) +
                 R"(","market_cap_rank":)" + std::to_string(10 + i) +
                 R"(,"thumb":"https://example.com/t.png"},)";
    }
    std::string json =
        R"({"coins":[{"id":"ethereum","name":"Ethereum","api_symbol":"ethereum","symbol":"ETH",)"
        R"("market_cap_rank":2,"thumb":"https://coin-images.coingecko.com/coins/images/279/thumb/ethereum.png",)"
        R"("large":"https://coin-images.coingecko.com/coins/images/279/large/ethereum.png"},)" +
        coins.substr(0, coins.size() - 1) +
        R"(],"exchanges":[{"id":"x","name":"X"}],"icos":[],"categories":[],"nfts":[]})";
    std::vector<SymbolMatch> m;
    EXPECT_TRUE(parseCoinGeckoSearch(json.c_str(), m));
    EXPECT_TRUE(m.size() == 8);
    EXPECT_TRUE(m[0].symbol == "ETH" && m[0].name == "Ethereum" && m[0].priceId == "ethereum");
    EXPECT_TRUE(m[0].exchange.empty());
    EXPECT_TRUE(m[7].priceId == "coin-7");

    EXPECT_TRUE(parseCoinGeckoSearch(
        R"({"coins":[],"rwas":[],"exchanges":[],"icos":[],"categories":[],"nfts":[]})", m));
    EXPECT_TRUE(m.empty());
    // Rate limited: no "coins" list.
    EXPECT_TRUE(!parseCoinGeckoSearch(R"({"status":{"error_code":429,"error_message":"x"}})", m));
}

static void test_results_json() {
    std::printf("test_results_json\n");
    std::vector<SymbolMatch> m = {{"AAPL", "Apple \"Inc.\"", "NASDAQ", "AAPL"}};
    EXPECT_TRUE(symbolMatchesToJson(m) ==
                R"([{"symbol":"AAPL","name":"Apple \"Inc.\"","exchange":"NASDAQ","priceId":"AAPL"}])");
    EXPECT_TRUE(symbolMatchesToJson({}) == "[]");
}

static void test_url_encode() {
    std::printf("test_url_encode\n");
    EXPECT_TRUE(urlEncode("VWCE.DE") == "VWCE.DE");
    EXPECT_TRUE(urlEncode("s&p 500") == "s%26p%20500");
    EXPECT_TRUE(urlEncode("a=b?c#d") == "a%3Db%3Fc%23d");
    EXPECT_TRUE(urlEncode("\xC5\xA1") == "%C5%A1");  // UTF-8 bytes of a non-ASCII letter
}

int main() {
    test_yahoo_keeps_stocks_and_etfs();
    test_yahoo_errors();
    test_coingecko_search();
    test_results_json();
    test_url_encode();
    return reportResults();
}
