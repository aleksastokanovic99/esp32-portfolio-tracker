// Unit conversions used when feeding prices into the portfolio.
//
// The portfolio itself is unit-agnostic: quantity and price just need to
// use the same unit. For gold we store quantity in GRAMS, so the price
// coming from the API (per troy ounce) must be converted to price per gram.

#pragma once

constexpr double kGramsPerTroyOunce = 31.1034768;

inline double pricePerGramFromTroyOunce(double pricePerOunce) {
    return pricePerOunce / kGramsPerTroyOunce;
}
