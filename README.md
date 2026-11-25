# ESP32 Portfolio Tracker & Market Watch

Embedded portfolio tracker running on an **ESP32-2432S024** ("Cheap Yellow Display", 2.4" ILI9341 TFT).
Shows live prices of Bitcoin, gold and stocks, and tracks a personal portfolio
(avg buy, quantity, realised / unrealised PnL) entered from a phone.

## Hardware
- ESP32-2432S024 (ESP32-WROOM-32, 240x320 ILI9341 SPI display, touch)

## Build
Built with [PlatformIO](https://platformio.org/):
```bash
pio run -t upload      # build & flash
pio device monitor     # serial monitor (115200)
```

## Development without the board
```bash
./scripts/run_tests.sh     # C++ unit tests on the PC (needs g++), run in Git Bash
./scripts/build_cli.sh     # builds build/portfolio_cli.exe, used by the dev server
```
```powershell
# Local stand-in for the ESP32 web server: serves web/ and the same REST API
powershell -ExecutionPolicy Bypass -File scripts/dev_server.ps1
# -> open http://localhost:8080/
```

## Roadmap
- [x] **v0** – project setup, "Hello display"
- [x] **v1** – WiFi + live BTC price (CoinGecko API)
- [x] **v2** – market watch: BTC, gold, stocks, periodic refresh
- [x] **v3** – portfolio data model + PnL calculations (stored in flash)
  - [x] trade ledger: portfolio is rebuilt by replaying trades in date order
  - [x] FIFO cost method: a sale consumes the oldest bought lots first
  - [x] broker fees: part of the buy cost (like IBKR avg price), reduce the sale result
  - [x] EUR cost basis using the historical EUR/USD rate on each trade date
  - [x] fetch the historical rate from Frankfurter when a trade is added
- [x] **v4** – web UI served by ESP32 for adding trades from a phone
  - [x] the page and the read-only API are served by the board at http://portfolio.local
  - [x] trades are added / deleted on the board (validated, saved safely to flash)
  - [x] symbol search through the board (Yahoo / CoinGecko)
  - [x] backup (export / import) of the trades
  - [x] the web "Hide" button also masks the amounts on the board's display
- [x] **v5** – multi-screen UI with touch navigation
- [ ] **v6** – polish: WiFi setup portal, error handling, screenshots
