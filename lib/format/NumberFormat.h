// Number formatting for the display - pure C++, unit-tested on the PC.
//
// Thousands separator ",", decimal point "." (the same style the web UI uses).
// A value that rounds to zero is shown without a sign ("0.00", not "-0.00").

#pragma once

#include <string>

// 1234567.891, 2 -> "1,234,567.89";  94321.4, 0 -> "94,321";  -12.5, 2 -> "-12.50"
std::string formatNumber(double value, int decimals);

// Always shows the sign of non-zero values: "+1,234.56", "-12.30", "0.00".
std::string formatSigned(double value, int decimals);

// Percent with a sign: 11.1111 -> "+11.11%" (2 decimals) or "+11%" (0 decimals).
std::string formatPercent(double percent, int decimals = 2);

// Price with as many decimals as its size needs:
// >= 1000 -> 0 ("90,250"), >= 1 -> 2 ("113.84"), below 1 -> 4 ("0.5123").
std::string formatPrice(double price);

// Quantity without trailing zeros (up to 6 decimals): 2 -> "2", 0.015 -> "0.015".
std::string formatQuantity(double quantity);
