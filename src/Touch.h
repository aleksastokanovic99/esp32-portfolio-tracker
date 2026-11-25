// Taps on the resistive touch screen (XPT2046, see platformio.ini).
//
// Only "was the screen tapped?" is needed (tap anywhere = next page), so the
// chip's pen-down signal on GPIO36 is enough - no coordinates, no calibration.
// GPIO36 is LOW while the screen is pressed.
//
// Debouncing:
//   - a press counts only after GPIO36 stayed LOW for 30 ms. This also
//     filters a known ESP32 quirk: with WiFi on, GPIO36/39 sometimes see
//     sub-microsecond glitches (that is also why no interrupt is used here);
//   - the next tap is possible only after the finger was lifted (HIGH for
//     100 ms), so holding the finger down changes the page just once.

#pragma once

#include <Arduino.h>

namespace touch {

void begin();

// Call on every loop() pass. Returns true exactly once per tap.
bool tapped(uint32_t nowMs);

}  // namespace touch
