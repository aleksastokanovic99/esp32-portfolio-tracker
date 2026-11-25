// Desktop tests for exchange trading hours and daylight saving time.
// Run with: ./scripts/run_tests.sh
//
// Reference dates (2026): Mar 8 = US DST starts, Mar 29 = EU DST starts,
// Oct 25 = EU DST ends, Nov 1 = US DST ends. 2026-11-24 is a Tuesday.

#include "../TestHelpers.h"

#include "MarketHours.h"

static const int kHour = 3600;

static void test_make_utc() {
    std::printf("test_make_utc\n");
    EXPECT_TRUE(makeUtc(1970, 1, 1) == 0);
    EXPECT_TRUE(makeUtc(2000, 3, 1) == 951868800);            // leap year 2000
    EXPECT_TRUE(makeUtc(2026, 11, 24, 15, 30) == 1795534200);
}

static void test_new_york_dst_switch() {
    std::printf("test_new_york_dst_switch\n");
    // Starts 2026-03-08 02:00 EST = 07:00 UTC.
    EXPECT_TRUE(newYorkUtcOffset(makeUtc(2026, 3, 8, 6, 59, 59)) == -5 * kHour);
    EXPECT_TRUE(newYorkUtcOffset(makeUtc(2026, 3, 8, 7, 0, 0)) == -4 * kHour);
    // Ends 2026-11-01 02:00 EDT = 06:00 UTC.
    EXPECT_TRUE(newYorkUtcOffset(makeUtc(2026, 11, 1, 5, 59, 59)) == -4 * kHour);
    EXPECT_TRUE(newYorkUtcOffset(makeUtc(2026, 11, 1, 6, 0, 0)) == -5 * kHour);
    // Another year: 2027 starts on March 14.
    EXPECT_TRUE(newYorkUtcOffset(makeUtc(2027, 3, 14, 6, 59)) == -5 * kHour);
    EXPECT_TRUE(newYorkUtcOffset(makeUtc(2027, 3, 14, 7, 0)) == -4 * kHour);
}

static void test_frankfurt_dst_switch() {
    std::printf("test_frankfurt_dst_switch\n");
    // 2026-03-29 and 2026-10-25, both at 01:00 UTC.
    EXPECT_TRUE(frankfurtUtcOffset(makeUtc(2026, 3, 29, 0, 59, 59)) == 1 * kHour);
    EXPECT_TRUE(frankfurtUtcOffset(makeUtc(2026, 3, 29, 1, 0, 0)) == 2 * kHour);
    EXPECT_TRUE(frankfurtUtcOffset(makeUtc(2026, 10, 25, 0, 59, 59)) == 2 * kHour);
    EXPECT_TRUE(frankfurtUtcOffset(makeUtc(2026, 10, 25, 1, 0, 0)) == 1 * kHour);
}

static void test_us_session_winter() {
    std::printf("test_us_session_winter\n");
    // Tuesday 2026-11-24, EST (UTC-5): 09:30-16:00 = 14:30-21:00 UTC.
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 11, 24, 14, 29)));
    EXPECT_TRUE(isUsMarketOpen(makeUtc(2026, 11, 24, 14, 30)));
    EXPECT_TRUE(isUsMarketOpen(makeUtc(2026, 11, 24, 20, 59)));
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 11, 24, 21, 0)));
}

static void test_us_session_summer() {
    std::printf("test_us_session_summer\n");
    // Wednesday 2026-07-15, EDT (UTC-4): 09:30-16:00 = 13:30-20:00 UTC.
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 7, 15, 13, 29)));
    EXPECT_TRUE(isUsMarketOpen(makeUtc(2026, 7, 15, 13, 30)));
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 7, 15, 20, 0)));
}

// Between Mar 8 and Mar 29 the US is already on summer time but Europe
// is not - New York is only 5 hours behind Belgrade instead of 6.
static void test_us_session_in_dst_gap() {
    std::printf("test_us_session_in_dst_gap\n");
    // Tuesday 2026-03-10: opens 13:30 UTC = 14:30 in Belgrade (not 15:30).
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 3, 10, 13, 29)));
    EXPECT_TRUE(isUsMarketOpen(makeUtc(2026, 3, 10, 13, 30)));
}

static void test_weekend_is_closed() {
    std::printf("test_weekend_is_closed\n");
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 11, 28, 16, 0)));  // Saturday
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 11, 29, 16, 0)));  // Sunday
    EXPECT_TRUE(!isXetraOpen(makeUtc(2026, 11, 28, 10, 0)));
    // Monday 00:30 UTC is still Sunday 19:30 in New York -> closed.
    EXPECT_TRUE(!isUsMarketOpen(makeUtc(2026, 11, 30, 0, 30)));
}

static void test_xetra_session() {
    std::printf("test_xetra_session\n");
    // Winter, CET (UTC+1): 09:00-17:30 = 08:00-16:30 UTC.
    EXPECT_TRUE(!isXetraOpen(makeUtc(2026, 11, 24, 7, 59)));
    EXPECT_TRUE(isXetraOpen(makeUtc(2026, 11, 24, 8, 0)));
    EXPECT_TRUE(isXetraOpen(makeUtc(2026, 11, 24, 16, 29)));
    EXPECT_TRUE(!isXetraOpen(makeUtc(2026, 11, 24, 16, 30)));
    // Summer, CEST (UTC+2): 09:00 = 07:00 UTC.
    EXPECT_TRUE(!isXetraOpen(makeUtc(2026, 7, 15, 6, 59)));
    EXPECT_TRUE(isXetraOpen(makeUtc(2026, 7, 15, 7, 0)));
}

int main() {
    test_make_utc();
    test_new_york_dst_switch();
    test_frankfurt_dst_switch();
    test_us_session_winter();
    test_us_session_summer();
    test_us_session_in_dst_gap();
    test_weekend_is_closed();
    test_xetra_session();
    return reportResults();
}
