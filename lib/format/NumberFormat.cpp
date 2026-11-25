#include "NumberFormat.h"

#include <cmath>
#include <cstdio>

// Absolute value, rounded to `decimals`, with thousands separators.
static std::string formatAbsolute(double value, int decimals) {
    char raw[48];
    std::snprintf(raw, sizeof(raw), "%.*f", decimals, std::fabs(value));
    std::string text(raw);

    std::string::size_type point = text.find('.');
    std::string integer = point == std::string::npos ? text : text.substr(0, point);
    std::string fraction = point == std::string::npos ? "" : text.substr(point);

    std::string grouped;
    int n = static_cast<int>(integer.size());
    for (int i = 0; i < n; i++) {
        grouped += integer[i];
        int left = n - 1 - i;  // digits still to come
        if (left > 0 && left % 3 == 0) grouped += ',';
    }
    return grouped + fraction;
}

// "0", "0.00", "0,000.00"... -> true
static bool isZeroText(const std::string& text) {
    for (char c : text) {
        if (c != '0' && c != '.' && c != ',') return false;
    }
    return true;
}

std::string formatNumber(double value, int decimals) {
    std::string text = formatAbsolute(value, decimals);
    return (value < 0 && !isZeroText(text)) ? "-" + text : text;
}

std::string formatSigned(double value, int decimals) {
    std::string text = formatAbsolute(value, decimals);
    if (isZeroText(text)) return text;
    return (value > 0 ? "+" : "-") + text;
}

std::string formatPercent(double percent, int decimals) {
    return formatSigned(percent, decimals) + "%";
}
