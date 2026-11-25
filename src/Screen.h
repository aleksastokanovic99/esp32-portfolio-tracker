// Everything drawn on the 2.4" display (320x240, landscape). One page:
//
//   BTC                          $94,321     <- market rows (USD)
//   GOLD                        $2,812.40
//   SPY                           $601.20
//   ------------------------------------
//   Invested                           --    <- portfolio rows (EUR, step 4)
//   Value                              --
//   Unrealised                         --
//   Realised                           --
//   (message line - only when there is a problem)
//
// The static parts (labels, divider) are drawn once in begin(); the value
// functions only repaint their own row, so the screen never flickers.

#pragma once

#include <Arduino.h>

namespace screen {

enum class MarketRow { BTC = 0, GOLD = 1, SPY = 2 };

enum class Message { INFO, ERROR };

// Initializes the display and draws the static layout.
void begin();

// Replaces the value of one market row, e.g. "$94,321".
void showMarketValue(MarketRow row, const String& text);

// Bottom line: shows a message, or clears it.
void showMessage(const String& text, Message kind);
void clearMessage();

}  // namespace screen
