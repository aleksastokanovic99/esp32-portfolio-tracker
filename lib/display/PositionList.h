// Text for the position pages of the display - pure C++, unit-tested on the PC.
//
// One line per OPEN position, everything in the currency the position was
// bought in (EUR positions in EUR, USD positions in USD):
//   symbol   META                         percent  +9%
//   detail   2 @ 550.00 > 600.00          amount   +100 USD
// detail = quantity @ average buy price > current price. Gold: quantity in
// grams, prices per troy ounce (as the market quotes it).
//
// Sorted by unrealised PnL % (best first); positions without a price go last.
//
// hideAmounts (the web "Hide" button): quantity and PnL amount become "****";
// prices and percentages stay, like on the web page.

#pragma once

#include <map>
#include <string>
#include <vector>

#include "Portfolio.h"
#include "Valuation.h"

enum class Tone { NEUTRAL, GAIN, LOSS, NO_PRICE };

struct PositionLine {
    std::string symbol;
    std::string detail;
    std::string percent;  // "+9%"; "" without a price
    std::string amount;   // "+100 USD"; "no price" without a price
    Tone tone = Tone::NEUTRAL;
    double sortPercent = 0.0;
};

// `portfolio` should already have current prices (see applyQuotes).
std::vector<PositionLine> buildPositionLines(const Portfolio& portfolio,
                                             const std::map<std::string, AssetInfo>& assets,
                                             bool hideAmounts = false);

// What a hidden amount looks like (display and web page).
extern const char* const kHiddenAmount;
