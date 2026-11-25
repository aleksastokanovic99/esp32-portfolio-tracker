#include "TimeSync.h"

#include <Arduino.h>

#include <ctime>

namespace timesync {

// Any time before this (2023-11-14) means "not synced yet".
static const time_t kValidAfter = 1700000000;

void begin() {
    // Offsets 0, 0: keep the system clock in UTC.
    configTime(0, 0, "pool.ntp.org", "time.google.com");
}

bool isSynced() {
    return time(nullptr) > kValidAfter;
}

int64_t nowUtc() {
    return static_cast<int64_t>(time(nullptr));
}

}  // namespace timesync
