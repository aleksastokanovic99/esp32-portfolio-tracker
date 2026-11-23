// Iteracija 0: "Hello display"
// Cilj: proveriti da toolchain, upload i konfiguracija displeja rade.

#include <Arduino.h>
#include <TFT_eSPI.h>

TFT_eSPI tft;  // pinovi i drajver dolaze iz build_flags u platformio.ini

void setup() {
    Serial.begin(115200);
    Serial.println("Portfolio Tracker - boot");

    tft.init();
    tft.setRotation(1);          // 1 = landscape (320x240)
    tft.fillScreen(TFT_BLACK);

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(MC_DATUM);  // tekst centriran oko zadate tacke
    tft.drawString("Portfolio Tracker", tft.width() / 2, tft.height() / 2 - 20, 4);

    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawString("Hello, ESP32!", tft.width() / 2, tft.height() / 2 + 20, 2);
}

void loop() {
    // Za sada nista - u sledecoj iteraciji ovde ide osvezavanje cene BTC-a.
}
