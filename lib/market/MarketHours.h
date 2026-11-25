// Exchange trading hours - pure C++, no Arduino dependencies, unit-tested on the PC.
//
// Used to spend API credits only when prices can actually change
// (Twelve Data: 800 credits/day).
//
// All functions take UTC time as seconds since 1970-01-01 (Unix time), which
// is what the ESP32 gets from NTP. Daylight saving time is computed from the
// official rules instead of relying on the system's time zone database:
//   USA : 2nd Sunday of March 02:00 local -> 1st Sunday of November 02:00 local
//   EU  : last Sunday of March 01:00 UTC  -> last Sunday of October 01:00 UTC
//
// Exchange holidays are NOT handled: on those days a few credits are wasted,
// which is cheaper than maintaining a holiday calendar.

#pragma once

#include <cstdint>

using UnixTime = int64_t;  // seconds since 1970-01-01 00:00:00 UTC

// Builds a UTC timestamp from a calendar date and time (month 1-12).
UnixTime makeUtc(int year, int month, int day, int hour = 0, int minute = 0, int second = 0);

// Offset of local time from UTC in seconds, including daylight saving time.
int newYorkUtcOffset(UnixTime utc);   // -5 h (EST) or -4 h (EDT)
int frankfurtUtcOffset(UnixTime utc); // +1 h (CET) or +2 h (CEST)

// Regular trading sessions, Monday to Friday:
bool isUsMarketOpen(UnixTime utc);    // NYSE / NASDAQ 09:30-16:00 New York time
bool isXetraOpen(UnixTime utc);       // XETRA 09:00-17:30 Frankfurt time
