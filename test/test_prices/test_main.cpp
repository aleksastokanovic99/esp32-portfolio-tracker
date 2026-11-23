// Desktop tests for the API response parsers (no ESP32 needed).
// The JSON samples are real responses captured with curl on 2026-11-23,
// except the Twelve Data batch ones, which follow the documented format.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <string>

#include "PriceParsers.h"

// ---------------- CoinGecko ----------------

static void test_coingecko() {
    std::printf("test_coingecko\n");
    const char* ok = R"({"bitcoin":{"usd":61193,"eur":56144}})";
    double price = 0;
    EXPECT_TRUE(parseCoinGeckoPrice(ok, "bitcoin", "eur", price));
    EXPECT_NEAR(price, 56144);
    EXPECT_TRUE(parseCoinGeckoPrice(ok, "bitcoin", "usd", price));
    EXPECT_NEAR(price, 61193);

    // Unknown coin -> empty object; output must stay untouched.
    price = -1;
    EXPECT_TRUE(!parseCoinGeckoPrice("{}", "bitcoin", "eur", price));
    EXPECT_TRUE(!parseCoinGeckoPrice(ok, "bitcoin", "gbp", price));
    EXPECT_NEAR(price, -1);
}

// ---------------- gold-api.com ----------------

static void test_gold_api() {
    std::printf("test_gold_api\n");
    const char* ok =
        R"({"currency":"USD","currencySymbol":"$","exchangeRate":1.0,"name":"Gold",)"
        R"("price":3642.100098,"symbol":"XAU","updatedAt":"2026-11-23T20:00:13Z",)"
        R"("updatedAtReadable":"a few seconds ago"})";
    double perOunce = 0;
    EXPECT_TRUE(parseGoldApiPrice(ok, perOunce));
    EXPECT_NEAR(perOunce, 3642.100098);
}

// ---------------- Frankfurter ----------------

static void test_frankfurter() {
    std::printf("test_frankfurter\n");
    // Requested 2025-03-15 (Saturday) -> got Friday's rate.
    const char* ok = R"({"amount":1.0,"base":"EUR","date":"2025-03-14","rates":{"USD":1.0889}})";
    double rate = 0;
    std::string date;
    EXPECT_TRUE(parseFrankfurterRate(ok, "USD", rate, date));
    EXPECT_NEAR(rate, 1.0889);
    EXPECT_TRUE(date == "2025-03-14");

    EXPECT_TRUE(!parseFrankfurterRate(ok, "GBP", rate, date));
}

// ---------------- Twelve Data ----------------

static void test_twelvedata_single() {
    std::printf("test_twelvedata_single\n");
    std::map<std::string, double> prices;
    EXPECT_TRUE(parseTwelveDataPrices(R"({"price":"350.16"})", {"AAPL"}, prices) == 1);
    EXPECT_NEAR(prices["AAPL"], 350.16);
}

static void test_twelvedata_batch() {
    std::printf("test_twelvedata_batch\n");
    const char* json =
        R"({"AAPL":{"price":"350.16"},"SPY":{"price":"601.20"},)"
        R"("XXXX":{"code":400,"message":"symbol not found","status":"error"}})";
    std::map<std::string, double> prices;
    EXPECT_TRUE(parseTwelveDataPrices(json, {"AAPL", "SPY", "XXXX"}, prices) == 2);
    EXPECT_NEAR(prices["AAPL"], 350.16);
    EXPECT_NEAR(prices["SPY"], 601.20);
    EXPECT_TRUE(prices.count("XXXX") == 0);
}

static void test_twelvedata_errors() {
    std::printf("test_twelvedata_errors\n");
    std::map<std::string, double> prices;
    // Whole request rejected (bad key, out of credits...).
    const char* err = R"({"code":429,"message":"You have run out of API credits","status":"error"})";
    EXPECT_TRUE(parseTwelveDataPrices(err, {"AAPL"}, prices) == 0);
    EXPECT_TRUE(parseTwelveDataPrices(err, {"AAPL", "SPY"}, prices) == 0);
    // Garbage price string.
    EXPECT_TRUE(parseTwelveDataPrices(R"({"price":"12x"})", {"AAPL"}, prices) == 0);
    EXPECT_TRUE(prices.empty());
}

// ---------------- Yahoo Finance ----------------

static void test_yahoo() {
    std::printf("test_yahoo\n");
    const char* ok =
        R"({"chart":{"result":[{"meta":{"currency":"EUR","symbol":"VWCE.DE","exchangeName":"GER",)"
        R"("fullExchangeName":"XETRA","instrumentType":"ETF","firstTradeDate":1564383600,)"
        R"("regularMarketTime":1795451758,"hasPrePostMarketData":false,"gmtoffset":3600,)"
        R"("timezone":"CET","exchangeTimezoneName":"Europe/Berlin","regularMarketPrice":165.04,)"
        R"("regularMarketChangePercent":3.577,"fulldayPrice":165.04,"fulldayChange":5.7,)"
        R"("fulldayChangePercent":3.577,"fiftyTwoWeekHigh":173.96,"fiftyTwoWeekLow":140.52,)"
        R"("regularMarketDayHigh":165.78,"regularMarketDayLow":159.9,"regularMarketVolume":760309,)"
        R"("longName":"Vanguard FTSE All-World UCITS ETF USD Accumulation",)"
        R"("shortName":"Vanguard FTSE All-World U.ETF R","chartPreviousClose":159.34,"priceHint":2,)"
        R"("currentTradingPeriod":{"pre":{"timezone":"CET","end":1795420800,"start":1795413600,)"
        R"("gmtoffset":3600},"regular":{"timezone":"CET","end":1795451400,"start":1795420800,)"
        R"("gmtoffset":3600},"post":{"timezone":"CET","end":1795462200,"start":1795451400,)"
        R"("gmtoffset":3600}},"dataGranularity":"1d","range":"1d","validRanges":["1d","5d","1mo",)"
        R"("3mo","6mo","1y","2y","5y","10y","ytd","max"]},"timestamp":[1795451758],)"
        R"("indicators":{"quote":[{"volume":[760309],"high":[165.77999877929688],)"
        R"("low":[159.89999389648438],"close":[165.0399932861328],"open":[160.0]}],)"
        R"("adjclose":[{"adjclose":[165.0399932861328]}]}}],"error":null}})";
    double price = 0;
    std::string currency;
    EXPECT_TRUE(parseYahooChartPrice(ok, price, currency));
    EXPECT_NEAR(price, 165.04);
    EXPECT_TRUE(currency == "EUR");

    const char* notFound =
        R"({"chart":{"result":null,"error":{"code":"Not Found",)"
        R"("description":"No data found, symbol may be delisted"}}})";
    EXPECT_TRUE(!parseYahooChartPrice(notFound, price, currency));
}

// ---------------- Common ----------------

static void test_malformed_json() {
    std::printf("test_malformed_json\n");
    double p = 0;
    std::string s;
    std::map<std::string, double> m;
    const char* bad = "<html>502 Bad Gateway</html>";  // e.g. a proxy error page
    EXPECT_TRUE(!parseCoinGeckoPrice(bad, "bitcoin", "eur", p));
    EXPECT_TRUE(!parseGoldApiPrice(bad, p));
    EXPECT_TRUE(!parseFrankfurterRate(bad, "USD", p, s));
    EXPECT_TRUE(parseTwelveDataPrices(bad, {"AAPL"}, m) == 0);
    EXPECT_TRUE(!parseYahooChartPrice(bad, p, s));
    EXPECT_TRUE(!parseGoldApiPrice("", p));
}

int main() {
    test_coingecko();
    test_gold_api();
    test_frankfurter();
    test_twelvedata_single();
    test_twelvedata_batch();
    test_twelvedata_errors();
    test_yahoo();
    test_malformed_json();
    return reportResults();
}
