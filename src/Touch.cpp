#include "Touch.h"

namespace touch {

static const int kPenDownPin = 36;          // XPT2046 PENIRQ, LOW while pressed
static const uint32_t kPressMs = 30;        // LOW at least this long = a press
static const uint32_t kReleaseMs = 100;     // HIGH at least this long = lifted

static bool rawLow = false;       // current pin level (LOW = pressed)
static uint32_t changedAt = 0;    // when rawLow last changed
static bool down = false;         // a press was reported and not yet released

void begin() {
    pinMode(kPenDownPin, INPUT);  // GPIO36 is input-only; the chip drives it
}

bool tapped(uint32_t nowMs) {
    bool low = digitalRead(kPenDownPin) == LOW;
    if (low != rawLow) {
        rawLow = low;
        changedAt = nowMs;
    }
    uint32_t stableFor = nowMs - changedAt;

    if (!down && rawLow && stableFor >= kPressMs) {
        down = true;
        return true;  // the tap
    }
    if (down && !rawLow && stableFor >= kReleaseMs) {
        down = false;  // finger lifted - ready for the next tap
    }
    return false;
}

}  // namespace touch
