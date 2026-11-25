// Everything drawn on the 2.4" display (320x240, landscape). Two kinds of pages,
// switched by tapping the screen (see main.cpp):
//
// Overview page:
//   BTC                            $94,321    <- market rows (USD)
//   GOLD                            $2,812
//   SPY                               $601
//   ------------ PORTFOLIO EUR ------------
//   Invested                        11,111    <- portfolio totals (EUR)
//   Value                           12,345
//   Unrealised                +1,235  +11%    <- green / red
//   Realised                    +345   +9%
//
// Positions page(s), 4 positions each:
//   POSITIONS                          1/2
//   META                               +9%    <- symbol, unrealised % (green / red)
//   2 @ 550.00 > 600.00           +100 USD    <- qty @ avg > now, PnL in own currency
//   ...
//
// Bottom line on every page:
//   portfolio.local  |  192.168.1.47          <- or the most important problem
//
// The web "Hide" button masks the amounts (EUR totals, quantities, PnL
// amounts) with ****; prices and percentages stay visible.
//
// Values are repainted only when their text changes, so nothing flickers.

#pragma once

#include <Arduino.h>

#include <vector>

#include "PositionList.h"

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
    bool hideAmounts;          // web "Hide" button: amounts shown as ****
};

// How many positions fit on one positions page.
const int kPositionsPerPage = 4;

// Initializes the display and shows the (empty) overview page.
void begin();

// --- Overview page ---
// Clears the page area and draws the labels; values show "--" until set.
void showOverviewPage();
void showMarketValue(MarketRow row, const String& text);
void showTotals(const Totals& totals);

// --- Positions page ---
// `page` counts from 0 among the positions pages; `lines` are the (up to 4)
// positions on this page.
void showPositionsPage(int page, int pageCount, const std::vector<PositionLine>& lines);

// --- Bottom line (all pages) ---
void showMessage(const String& text, Message kind);
void clearMessage();

}  // namespace screen
