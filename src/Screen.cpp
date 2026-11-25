#include "Screen.h"

#include <TFT_eSPI.h>

#include "NumberFormat.h"

namespace screen {

static TFT_eSPI tft;  // pins and driver come from build_flags in platformio.ini

static const int kWidth = 320;
static const int kHeight = 240;

// Built-in TFT_eSPI fonts (enabled in platformio.ini). They contain only
// ASCII characters - no euro sign, so the currency is named in the divider.
static const int kFontSmall = 2;   // 16 px
static const int kFontMedium = 4;  // 26 px
static const int kRowHeight = 26;

// Layout: x of the label (left-aligned) and of the value (right-aligned).
static const int kLabelX = 10;
static const int kValueX = kWidth - 10;
static const int kLabelGap = 8;  // free pixels between a label and its value
static const int kPercentGap = 8;

// Vertical centers of the rows.
static const int kMarketRowY[] = {18, 46, 74};
static const int kDividerY = 93;
static const int kPortfolioRowY[] = {114, 142, 170, 198};
static const int kMessageY = 228;

enum PortfolioRow { INVESTED = 0, VALUE = 1, UNREALISED = 2, REALISED = 3 };

// One value area to the right of a label. Remembers what it shows, so it is
// repainted only when the text changes.
struct ValueArea {
    int y = 0;
    int left = 0;  // first x pixel the value may use (just right of the label)
    String shown;
};
static ValueArea market[3];
static ValueArea portfolio[4];

// Draws a label; returns the first x pixel a value may use to its right.
static int drawLabel(const char* text, int y, uint16_t color) {
    tft.setTextDatum(ML_DATUM);  // x,y = middle of the left edge
    tft.setTextColor(color, TFT_BLACK);
    tft.drawString(text, kLabelX, y, kFontMedium);
    return kLabelX + tft.textWidth(text, kFontMedium) + kLabelGap;
}

// Draws `main` (large) right-aligned, optionally followed by `suffix` (small),
// e.g. "+1,234.56" "+11.11%". Skipped when nothing changed.
static void drawValue(ValueArea& area, const String& main, uint16_t color,
                      const String& suffix = "") {
    String key = main + "|" + suffix + "|" + String(color);
    if (key == area.shown) return;
    area.shown = key;

    tft.fillRect(area.left, area.y - kRowHeight / 2, kValueX - area.left, kRowHeight, TFT_BLACK);
    tft.setTextDatum(MR_DATUM);  // x,y = middle of the right edge
    tft.setTextColor(color, TFT_BLACK);
    int right = kValueX;
    if (!suffix.isEmpty()) {
        tft.drawString(suffix, right, area.y, kFontSmall);
        right -= tft.textWidth(suffix, kFontSmall) + kPercentGap;
    }
    tft.drawString(main, right, area.y, kFontMedium);
}

// Matches what is shown: amounts are whole numbers, so |x| < 0.5 reads as "0".
static uint16_t pnlColor(double value) {
    if (value >= 0.5) return TFT_GREEN;
    if (value <= -0.5) return TFT_RED;
    return TFT_WHITE;
}

void begin() {
    tft.init();
    tft.setRotation(1);  // landscape
    tft.fillScreen(TFT_BLACK);

    const char* marketLabels[] = {"BTC", "GOLD", "SPY"};
    const uint16_t marketColors[] = {TFT_ORANGE, TFT_GOLD, TFT_SKYBLUE};
    for (int i = 0; i < 3; i++) {
        market[i].y = kMarketRowY[i];
        market[i].left = drawLabel(marketLabels[i], market[i].y, marketColors[i]);
        drawValue(market[i], "--", TFT_DARKGREY);
    }

    // Divider with the currency of everything below it.
    tft.drawFastHLine(kLabelX, kDividerY, kWidth - 2 * kLabelX, TFT_DARKGREY);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
    tft.drawString(" PORTFOLIO EUR ", kWidth / 2, kDividerY, kFontSmall);

    const char* portfolioLabels[] = {"Invested", "Value", "Unrealised", "Realised"};
    for (int i = 0; i < 4; i++) {
        portfolio[i].y = kPortfolioRowY[i];
        portfolio[i].left = drawLabel(portfolioLabels[i], portfolio[i].y, TFT_LIGHTGREY);
        drawValue(portfolio[i], "--", TFT_DARKGREY);
    }
}

void showMarketValue(MarketRow row, const String& text) {
    drawValue(market[static_cast<int>(row)], text, TFT_WHITE);
}

void showTotals(const Totals& t) {
    drawValue(portfolio[INVESTED], formatNumber(t.investedEur, 0).c_str(), TFT_WHITE);
    // Value is green above what was invested, red below (same as the unrealised PnL).
    drawValue(portfolio[VALUE], formatNumber(t.valueEur, 0).c_str(), pnlColor(t.unrealisedEur));
    drawValue(portfolio[UNREALISED], formatSigned(t.unrealisedEur, 0).c_str(),
              pnlColor(t.unrealisedEur), formatPercent(t.unrealisedPercent, 0).c_str());
    drawValue(portfolio[REALISED], formatSigned(t.realisedEur, 0).c_str(),
              pnlColor(t.realisedEur),
              t.hasRealisedPercent ? formatPercent(t.realisedPercent, 0).c_str() : "");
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

namespace screen {

bool readTouchRaw(uint16_t& x, uint16_t& y, uint16_t& z) {
#ifdef TOUCH_CS
    // TFT_eSPI talks to the XPT2046 over the display's SPI bus (chip select TOUCH_CS).
    z = tft.getTouchRawZ();
    if (z < 100) return false;  // no (or too light) pressure
    tft.getTouchRaw(&x, &y);
    return true;
#else
    x = y = z = 0;
    return false;
#endif
}

}  // namespace screen
