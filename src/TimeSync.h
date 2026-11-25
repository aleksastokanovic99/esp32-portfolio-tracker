// Current time from the internet (NTP).
//
// The ESP32 has no battery-backed clock: after power-on it thinks it is 1970.
// SNTP asks a time server for the correct time in the background and keeps
// the internal clock in sync. We only use UTC; time zones and daylight saving
// time are handled by lib/market/MarketHours.

#pragma once

#include <cstdint>

namespace timesync {

// Starts syncing in the background. Call after WiFi has been started.
void begin();

// False until the first answer from the time server arrived.
bool isSynced();

// Seconds since 1970-01-01 UTC (Unix time). Only meaningful when isSynced().
int64_t nowUtc();

}  // namespace timesync
