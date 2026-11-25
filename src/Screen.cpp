#include "Screen.h"

#include <TFT_eSPI.h>

namespace screen {

static TFT_eSPI tft;  // pins and driver come from build_flags in platformio.ini

static const int kWidth = 320;
static const int kHeight = 240;

// Built-in TFT_eSPI fonts (enabled in platformio.ini). They contain only
// ASCII characters - no euro sign, so amounts are written as "... EUR".
static const int kFontSmall = 2;   // 16 px
static const int kFontMedium = 4;  // 26 px

// Layout: x of the label (left-aligned) and of the value (right-aligned).
static const int kLabelX = 10;
static const int kValueX = kWidth - 10;
static const int kLabelGap = 8;  // free pixels between a label and its value

// Vertical centers of the rows.
static const int kMarketRowY[] = {18, 46, 74};
static const int kDividerY = 93;
static const int kPortfolioRowY[] = {114, 142, 170, 198};
static const int kMessageY = 228;

// Width available for each row's value, measured from its label in begin().
static int marketValueWidth[3];
static int portfolioValueWidth[4];

// Draws a label and returns how much width is left for the value on its right.
static int drawLabel(const char* text, int y, uint16_t color) {
    tft.setTextDatum(ML_DATUM);  // x,y = middle of the left edge
    tft.setTextColor(color, TFT_BLACK);
    tft.drawString(text, kLabelX, y, kFontMedium);
    int labelRight = kLabelX + tft.textWidth(text, kFontMedium);
    return kValueX - labelRight - kLabelGap;
}

// The padding paints `width` pixels with the background, so a shorter new
// value fully covers a longer old one - but never reaches into the label.
static void drawValue(const String& text, int y, int width, uint16_t color) {
    tft.setTextDatum(MR_DATUM);  // x,y = middle of the right edge
    tft.setTextColor(color, TFT_BLACK);
    tft.setTextPadding(width);
    tft.drawString(text, kValueX, y, kFontMedium);
    tft.setTextPadding(0);
}

void begin() {
    tft.init();
    tft.setRotation(1);  // landscape
    tft.fillScreen(TFT_BLACK);

    marketValueWidth[0] = drawLabel("BTC", kMarketRowY[0], TFT_ORANGE);
    marketValueWidth[1] = drawLabel("GOLD", kMarketRowY[1], TFT_GOLD);
    marketValueWidth[2] = drawLabel("SPY", kMarketRowY[2], TFT_SKYBLUE);
    for (int i = 0; i < 3; i++) {
        drawValue("--", kMarketRowY[i], marketValueWidth[i], TFT_DARKGREY);
    }

    tft.drawFastHLine(kLabelX, kDividerY, kWidth - 2 * kLabelX, TFT_DARKGREY);

    const char* portfolioLabels[] = {"Invested", "Value", "Unrealised", "Realised"};
    for (int i = 0; i < 4; i++) {
        portfolioValueWidth[i] = drawLabel(portfolioLabels[i], kPortfolioRowY[i], TFT_LIGHTGREY);
        drawValue("--", kPortfolioRowY[i], portfolioValueWidth[i], TFT_DARKGREY);
    }
}

void showMarketValue(MarketRow row, const String& text) {
    int i = static_cast<int>(row);
    drawValue(text, kMarketRowY[i], marketValueWidth[i], TFT_WHITE);
}

void showMessage(const String& text, Message kind) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextPadding(kWidth);
    tft.setTextColor(kind == Message::ERROR ? TFT_RED : TFT_DARKGREY, TFT_BLACK);
    tft.drawString(text, kWidth / 2, kMessageY, kFontSmall);
    tft.setTextPadding(0);
}

void clearMessage() {
    tft.fillRect(0, kMessageY - 10, kWidth, 20, TFT_BLACK);
}

}  // namespace screen
