#include "Screen.h"

#include <TFT_eSPI.h>

#include <cmath>

namespace screen {

static TFT_eSPI tft;  // pins and driver come from build_flags in platformio.ini

static const int kWidth = 320;
static const int kHeight = 240;

// Built-in TFT_eSPI fonts (enabled in platformio.ini):
//   2 = small (16 px), 4 = medium (26 px), 7 = 7-segment digits (48 px).
// Font 7 only has the characters 0-9 . : - so labels use font 2 / 4.
static const int kFontSmall = 2;
static const int kFontMedium = 4;
static const int kFontDigits = 7;

// 94321.4 -> "94,321"
static String withThousands(double value) {
    long rounded = std::lround(value);
    String digits(rounded < 0 ? -rounded : rounded);
    String out;
    int n = digits.length();
    for (int i = 0; i < n; i++) {
        out += digits[i];
        int left = n - 1 - i;  // digits still to come
        if (left > 0 && left % 3 == 0) out += ',';
    }
    return rounded < 0 ? String("-") + out : out;
}

void begin() {
    tft.init();
    tft.setRotation(1);  // landscape
    tft.fillScreen(TFT_BLACK);

    tft.setTextDatum(TC_DATUM);  // x,y = top center of the text
    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawString("BITCOIN", kWidth / 2, 14, kFontMedium);
}

void showBtcPrice(double eur, double usd) {
    tft.setTextDatum(MC_DATUM);  // x,y = middle center of the text
    // Padding = the width that gets painted with the background color, so a
    // shorter new value fully covers a longer old one (no clearing, no flicker).
    tft.setTextPadding(kWidth);

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(String(std::lround(eur)), kWidth / 2, 95, kFontDigits);

    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.drawString("EUR", kWidth / 2, 138, kFontSmall);

    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString("$" + withThousands(usd), kWidth / 2, 172, kFontMedium);

    tft.setTextPadding(0);
}

void showStatus(const String& text, Status kind) {
    uint16_t color = kind == Status::ERROR ? TFT_RED
                   : kind == Status::OK    ? TFT_GREEN
                                           : TFT_DARKGREY;
    tft.setTextDatum(MC_DATUM);
    tft.setTextPadding(kWidth);
    tft.setTextColor(color, TFT_BLACK);
    tft.drawString(text, kWidth / 2, kHeight - 14, kFontSmall);
    tft.setTextPadding(0);
}

}  // namespace screen
