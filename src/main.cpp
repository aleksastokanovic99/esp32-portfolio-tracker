// Iteration 0: "Hello display"
// Goal: verify that the toolchain, upload and display configuration work.

#include <Arduino.h>
#include <TFT_eSPI.h>

TFT_eSPI tft;  // pins and driver come from build_flags in platformio.ini

void setup() {
    Serial.begin(115200);
    Serial.println("Portfolio Tracker - boot");

    tft.init();
    tft.setRotation(1);          // 1 = landscape (320x240)
    tft.fillScreen(TFT_BLACK);

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(MC_DATUM);  // text centered on the given point
    tft.drawString("Portfolio Tracker", tft.width() / 2, tft.height() / 2 - 20, 4);

    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawString("Hello, ESP32!", tft.width() / 2, tft.height() / 2 + 20, 2);
}

void loop() {
    // Nothing yet - BTC price refresh will go here in a later iteration.
}
