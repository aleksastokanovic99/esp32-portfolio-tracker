// Everything drawn on the 2.4" display (320x240, landscape). Page 1:
//
//   BTC                            $94,321    <- market rows (USD)
//   GOLD                            $2,812
//   SPY                               $601
//   ------------ PORTFOLIO EUR ------------
//   Invested                        11,111    <- portfolio totals (EUR)
//   Value                           12,345
//   Unrealised                +1,235  +11%    <- green / red
//   Realised                    +345   +9%
//   WiFi OK  192.168.1.47                     <- or the most important problem
//
// The static parts (labels, divider) are drawn once in begin(). A value is
// repainted only when its text changes, so the screen doesn't flicker.

#pragma once

#include <Arduino.h>

namespace screen {

enum class MarketRow { BTC = 0, GOLD = 1, SPY = 2 };

enum class Message { INFO, ERROR };

struct Totals {
    double investedEur;
    double valueEur;
    double unrealisedEur;
    double unrealisedPercent;  // of investedEur
    double realisedEur;
    double realisedPercent;    // of the cost of what was sold
    bool hasRealisedPercent;   // false when nothing was sold yet
};

// Initializes the display and draws the static layout.
void begin();

// Replaces the value of one market row, e.g. "$94,321".
void showMarketValue(MarketRow row, const String& text);

// Fills the portfolio rows.
void showTotals(const Totals& totals);

// Raw reading of the resistive touch controller (XPT2046) - pressure z and
// uncalibrated x/y (0..4095). Returns false when not pressed.
bool readTouchRaw(uint16_t& x, uint16_t& y, uint16_t& z);

// Bottom line: shows a message, or clears it.
void showMessage(const String& text, Message kind);
void clearMessage();

}  // namespace screen
