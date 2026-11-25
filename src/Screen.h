// Everything drawn on the 2.4" display (320x240 in landscape).
//
// Layout (iteration 1):
//   top     : "BITCOIN" title
//   middle  : price in EUR (large) and USD (smaller)
//   bottom  : status line (WiFi, last update, errors)

#pragma once

#include <Arduino.h>

namespace screen {

// Colors of the status line.
enum class Status { INFO, OK, ERROR };

void begin();

// Redraws the price area.
void showBtcPrice(double eur, double usd);

// Overwrites the status line at the bottom of the screen.
void showStatus(const String& text, Status kind = Status::INFO);

}  // namespace screen
