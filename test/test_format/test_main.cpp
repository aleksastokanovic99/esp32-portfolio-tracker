// Desktop tests for number formatting on the display.
// Run with: ./scripts/run_tests.sh

#include "../TestHelpers.h"

#include <string>

#include "NumberFormat.h"

static void test_format_number() {
    std::printf("test_format_number\n");
    EXPECT_TRUE(formatNumber(0, 0) == "0");
    EXPECT_TRUE(formatNumber(999, 0) == "999");
    EXPECT_TRUE(formatNumber(1000, 0) == "1,000");
    EXPECT_TRUE(formatNumber(94321.4, 0) == "94,321");
    EXPECT_TRUE(formatNumber(1234567.891, 2) == "1,234,567.89");
    EXPECT_TRUE(formatNumber(999.996, 2) == "1,000.00");  // rounding carries over
    EXPECT_TRUE(formatNumber(-1234.5, 2) == "-1,234.50");
    EXPECT_TRUE(formatNumber(-0.001, 2) == "0.00");       // no "-0.00"
}

static void test_format_signed() {
    std::printf("test_format_signed\n");
    EXPECT_TRUE(formatSigned(1234.56, 2) == "+1,234.56");
    EXPECT_TRUE(formatSigned(-12.3, 2) == "-12.30");
    EXPECT_TRUE(formatSigned(0.004, 2) == "0.00");
    EXPECT_TRUE(formatSigned(-0.004, 2) == "0.00");
}

static void test_format_percent() {
    std::printf("test_format_percent\n");
    EXPECT_TRUE(formatPercent(11.1111) == "+11.11%");
    EXPECT_TRUE(formatPercent(-0.844) == "-0.84%");
    EXPECT_TRUE(formatPercent(0.001) == "0.00%");
    EXPECT_TRUE(formatPercent(11.1111, 0) == "+11%");
    EXPECT_TRUE(formatPercent(-8.6, 0) == "-9%");
    EXPECT_TRUE(formatPercent(0.4, 0) == "0%");
}

static void test_format_price() {
    std::printf("test_format_price\n");
    EXPECT_TRUE(formatPrice(90250.4) == "90,250");
    EXPECT_TRUE(formatPrice(1000) == "1,000");
    EXPECT_TRUE(formatPrice(113.8399) == "113.84");
    EXPECT_TRUE(formatPrice(1) == "1.00");
    EXPECT_TRUE(formatPrice(0.51234) == "0.5123");
}

static void test_format_quantity() {
    std::printf("test_format_quantity\n");
    EXPECT_TRUE(formatQuantity(2) == "2");
    EXPECT_TRUE(formatQuantity(0.015) == "0.015");
    EXPECT_TRUE(formatQuantity(1234.5) == "1,234.5");
    EXPECT_TRUE(formatQuantity(0.30000000000000004) == "0.3");  // floating-point noise
}

int main() {
    test_format_number();
    test_format_price();
    test_format_quantity();
    test_format_signed();
    test_format_percent();
    return reportResults();
}
