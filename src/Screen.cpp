#include "Screen.h"

#include <TFT_eSPI.h>

#include "NumberFormat.h"

namespace screen {

static TFT_eSPI tft;  // pins and driver come from build_flags in platformio.ini

static const int kWidth = 320;

// Built-in TFT_eSPI fonts (enabled in platformio.ini). They contain only
// ASCII characters - no euro sign, so the currency is named in the text.
static const int kFontSmall = 2;   // 16 px
static const int kFontMedium = 4;  // 26 px
static const int kRowHeight = 26;

// Layout: x of left-aligned labels and of right-aligned values.
static const int kLabelX = 10;
static const int kValueX = kWidth - 10;
static const int kLabelGap = 8;  // free pixels between a label and its value
static const int kPercentGap = 8;

// Everything above the message line belongs to the page; the message line
// (bottom) is shared by all pages and survives page switches.
static const int kPageBottom = 216;
static const int kMessageY = 228;

enum class Page { NONE, OVERVIEW, POSITIONS };
static Page shownPage = Page::NONE;

// ---------------------------------------------------------------------------
// Overview page
// ---------------------------------------------------------------------------

static const int kMarketRowY[] = {18, 46, 74};
static const int kDividerY = 93;
static const int kPortfolioRowY[] = {114, 142, 170, 198};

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
// e.g. "+1,235" "+11%". Skipped when nothing changed.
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

void showOverviewPage() {
    shownPage = Page::OVERVIEW;
    tft.fillRect(0, 0, kWidth, kPageBottom, TFT_BLACK);

    const char* marketLabels[] = {"BTC", "GOLD", "SPY"};
    const uint16_t marketColors[] = {TFT_ORANGE, TFT_GOLD, TFT_SKYBLUE};
    for (int i = 0; i < 3; i++) {
        market[i].y = kMarketRowY[i];
        market[i].left = drawLabel(marketLabels[i], market[i].y, marketColors[i]);
        market[i].shown = "";  // the page was cleared - next value must be drawn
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
        portfolio[i].shown = "";
        drawValue(portfolio[i], "--", TFT_DARKGREY);
    }
}

void showMarketValue(MarketRow row, const String& text) {
    if (shownPage != Page::OVERVIEW) return;
    drawValue(market[static_cast<int>(row)], text, TFT_WHITE);
}

void showTotals(const Totals& t) {
    if (shownPage != Page::OVERVIEW) return;
    // Hidden (web "Hide" button): amounts become ****, percentages and colors stay.
    auto amount = [&t](const std::string& text) { return t.hideAmounts ? kHiddenAmount : text; };
    drawValue(portfolio[INVESTED], amount(formatNumber(t.investedEur, 0)).c_str(), TFT_WHITE);
    // Value is green above what was invested, red below (same as the unrealised PnL).
    drawValue(portfolio[VALUE], amount(formatNumber(t.valueEur, 0)).c_str(),
              pnlColor(t.unrealisedEur));
    drawValue(portfolio[UNREALISED], amount(formatSigned(t.unrealisedEur, 0)).c_str(),
              pnlColor(t.unrealisedEur), formatPercent(t.unrealisedPercent, 0).c_str());
    drawValue(portfolio[REALISED], amount(formatSigned(t.realisedEur, 0)).c_str(),
              pnlColor(t.realisedEur),
              t.hasRealisedPercent ? formatPercent(t.realisedPercent, 0).c_str() : "");
}

// ---------------------------------------------------------------------------
// Positions page
// ---------------------------------------------------------------------------

static const int kHeaderY = 11;
static const int kSlotTop = 24;     // first position starts here
static const int kSlotHeight = 48;  // two text rows per position
static int shownPositionsPage = -1;
static int shownPositionsCount = -1;
static String slotShown[kPositionsPerPage];

static uint16_t toneColor(Tone tone) {
    switch (tone) {
        case Tone::GAIN: return TFT_GREEN;
        case Tone::LOSS: return TFT_RED;
        case Tone::NO_PRICE: return TFT_DARKGREY;
        default: return TFT_WHITE;
    }
}

// One position = two rows: symbol + percent (large), detail + amount (small).
static void drawSlot(int slot, const PositionLine* line) {
    String key = line == nullptr ? String("") :
        String(line->symbol.c_str()) + "|" + line->detail.c_str() + "|" +
        line->percent.c_str() + "|" + line->amount.c_str() + "|" +
        String(static_cast<int>(line->tone));
    if (key == slotShown[slot]) return;
    slotShown[slot] = key;

    int top = kSlotTop + slot * kSlotHeight;
    tft.fillRect(0, top, kWidth, kSlotHeight, TFT_BLACK);
    if (line == nullptr) return;  // empty slot on the last page

    int rowA = top + 14;
    int rowB = top + 36;
    uint16_t color = toneColor(line->tone);

    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString(line->symbol.c_str(), kLabelX, rowA, kFontMedium);
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.drawString(line->detail.c_str(), kLabelX, rowB, kFontSmall);

    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(color, TFT_BLACK);
    if (!line->percent.empty()) {
        tft.drawString(line->percent.c_str(), kValueX, rowA, kFontMedium);
    }
    tft.drawString(line->amount.c_str(), kValueX, rowB, kFontSmall);
}

void showPositionsPage(int page, int pageCount, const std::vector<PositionLine>& lines) {
    // A different page (or a new page count): start from a clean page.
    if (shownPage != Page::POSITIONS || page != shownPositionsPage ||
        pageCount != shownPositionsCount) {
        shownPage = Page::POSITIONS;
        shownPositionsPage = page;
        shownPositionsCount = pageCount;
        tft.fillRect(0, 0, kWidth, kPageBottom, TFT_BLACK);
        for (String& s : slotShown) s = "-";  // force every slot to be drawn

        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.setTextDatum(ML_DATUM);
        tft.drawString("POSITIONS", kLabelX, kHeaderY, kFontSmall);
        tft.setTextDatum(MR_DATUM);
        tft.drawString(String(page + 1) + "/" + String(pageCount), kValueX, kHeaderY, kFontSmall);
    }
    for (int slot = 0; slot < kPositionsPerPage; slot++) {
        drawSlot(slot, slot < static_cast<int>(lines.size()) ? &lines[slot] : nullptr);
    }
}

// ---------------------------------------------------------------------------
// Common
// ---------------------------------------------------------------------------

void begin() {
    tft.init();
    // Landscape, turned by 180 degrees to fit how the board stands on the
    // desk. Rotations go in 90 degree steps: 1 = landscape, 3 = upside down.
    tft.setRotation(3);
    tft.fillScreen(TFT_BLACK);
    showOverviewPage();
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
