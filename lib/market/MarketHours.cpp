#include "MarketHours.h"

static const int64_t kSecondsPerDay = 24 * 60 * 60;
static const int kHour = 60 * 60;

// Days since 1970-01-01 for a calendar date (proleptic Gregorian calendar).
// Algorithm by Howard Hinnant ("days_from_civil"); works for any year.
static int64_t daysFromCivil(int year, int month, int day) {
    year -= month <= 2 ? 1 : 0;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const int64_t yearOfEra = year - era * 400;                                  // [0, 399]
    const int64_t dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int64_t dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

// Calendar year of a day number (inverse of daysFromCivil, year only).
static int yearFromDays(int64_t days) {
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int64_t dayOfEra = days - era * 146097;
    const int64_t yearOfEra =
        (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const int64_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const int64_t mp = (5 * dayOfYear + 2) / 153;
    const int month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    return static_cast<int>(yearOfEra + era * 400 + (month <= 2 ? 1 : 0));
}

// Floor division, so times before 1970 also land on the right day.
static int64_t dayNumber(UnixTime t) {
    return t >= 0 ? t / kSecondsPerDay : -((-t + kSecondsPerDay - 1) / kSecondsPerDay);
}

// 0 = Sunday ... 6 = Saturday. 1970-01-01 was a Thursday (4).
static int weekday(int64_t days) {
    return static_cast<int>(((days % 7) + 7 + 4) % 7);
}

// Day number of the n-th Sunday (1 = first) of a month.
static int64_t nthSunday(int year, int month, int n) {
    int64_t first = daysFromCivil(year, month, 1);
    int64_t firstSunday = first + (7 - weekday(first)) % 7;
    return firstSunday + 7 * (n - 1);
}

// Day number of the last Sunday of a month (month 1-11 is enough here).
static int64_t lastSunday(int year, int month) {
    int64_t last = daysFromCivil(year, month + 1, 1) - 1;
    return last - weekday(last);
}

UnixTime makeUtc(int year, int month, int day, int hour, int minute, int second) {
    return daysFromCivil(year, month, day) * kSecondsPerDay + hour * kHour + minute * 60 +
           second;
}

int newYorkUtcOffset(UnixTime utc) {
    int year = yearFromDays(dayNumber(utc));
    // 02:00 EST = 07:00 UTC (start); 02:00 EDT = 06:00 UTC (end).
    UnixTime dstStart = nthSunday(year, 3, 2) * kSecondsPerDay + 7 * kHour;
    UnixTime dstEnd = nthSunday(year, 11, 1) * kSecondsPerDay + 6 * kHour;
    bool summer = utc >= dstStart && utc < dstEnd;
    return summer ? -4 * kHour : -5 * kHour;
}

int frankfurtUtcOffset(UnixTime utc) {
    int year = yearFromDays(dayNumber(utc));
    // EU switches at 01:00 UTC on both dates.
    UnixTime dstStart = lastSunday(year, 3) * kSecondsPerDay + 1 * kHour;
    UnixTime dstEnd = lastSunday(year, 10) * kSecondsPerDay + 1 * kHour;
    bool summer = utc >= dstStart && utc < dstEnd;
    return summer ? 2 * kHour : 1 * kHour;
}

// Is local time (UTC + offset) on a weekday between open and close (minutes after midnight)?
static bool isSessionOpen(UnixTime utc, int utcOffset, int openMinute, int closeMinute) {
    UnixTime local = utc + utcOffset;
    int64_t day = dayNumber(local);
    int wd = weekday(day);
    if (wd == 0 || wd == 6) {
        return false;  // weekend
    }
    int minuteOfDay = static_cast<int>((local - day * kSecondsPerDay) / 60);
    return minuteOfDay >= openMinute && minuteOfDay < closeMinute;
}

bool isUsMarketOpen(UnixTime utc) {
    return isSessionOpen(utc, newYorkUtcOffset(utc), 9 * 60 + 30, 16 * 60);
}

bool isXetraOpen(UnixTime utc) {
    return isSessionOpen(utc, frankfurtUtcOffset(utc), 9 * 60, 17 * 60 + 30);
}
