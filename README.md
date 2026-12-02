# ESP32 Portfolio Tracker & Market Watch

A desk gadget that shows live market prices and my investment portfolio on a
2.4" touch screen. Trades are entered from a phone: the board serves its own
web page on the home network and stores everything in its flash memory - no
cloud, no PC, no account.

Built on the **ESP32-2432S024R** ("Cheap Yellow Display") in C++ with
PlatformIO. The portfolio math lives in plain C++ libraries that are
unit-tested on the PC; the firmware only adds the hardware and the network.

| Overview page | Positions page | Phone |
|:---:|:---:|:---:|
| ![Overview page: BTC, gold and SPY prices, portfolio totals](docs/images/overview.jpg) | ![Positions page: quantity, average buy price, current price and PnL](docs/images/positions.jpg) | ![Web page on a phone: the New trade form](docs/images/phone.jpg) |

<sub>Amounts are masked with the Hide setting; prices and percentages stay visible.</sub>

## Features

**On the display** (landscape, tap anywhere for the next page)
- **Overview:** BTC, gold and SPY in USD; portfolio totals in EUR: invested,
  value, unrealised and realised PnL with percentages (green / red).
- **Positions:** 4 per page, best % first. Each in the currency it was bought
  in: `quantity @ average buy price > current price`, PnL amount and %.
- **Bottom line:** the address of the web page (`portfolio.local | IP`), or
  the most important problem (no WiFi, a failing price source, a position
  without a price).

**On the phone** (`http://portfolio.local`)
- Add a trade (buy / sell, stock / ETF / crypto / gold, fee), with a symbol
  search (Yahoo Finance, CoinGecko).
- Portfolio with open and closed positions; trade history with delete.
- **Hide** button: masks all amounts with `****` - on the page *and* on the
  board's display. Prices and percentages stay visible.
- **Backup:** export all trades to a JSON file, import them back.

**Portfolio math**
- The portfolio is never stored - it is rebuilt by replaying the trades in
  date order, so deleting a trade behaves as if it never happened.
- **FIFO:** a sale consumes the oldest bought lots first; realised PnL and
  realised % come from exactly those lots.
- **Broker fees** like Interactive Brokers: a buy's fee is part of the cost
  (the average price includes it), a sell's fee reduces the result.
- **EUR totals** with the historical EUR/USD rate of each trade date, so a
  USD position's EUR result includes the currency move.
- Gold is entered in grams, priced per troy ounce (as markets quote it).
- Every change is validated first: you can't sell more than you held on that
  date, or delete a buy that a later sell depends on.

## Hardware

| Part | Details |
|---|---|
| Board | ESP32-2432S024**R** - ESP32-WROOM-32, 4 MB flash, 240 MHz |
| Display | 2.4" ILI9341, 320x240, SPI |
| Touch | **Resistive** XPT2046 on the display's SPI bus (CS = GPIO33, pen-down = GPIO36) |

> Many listings call this board "capacitive". Mine was the resistive variant
> (no I2C touch chip); if yours is capacitive, the touch pins differ.

Nothing else is needed - a USB cable for power and flashing.

## Architecture

```mermaid
flowchart LR
    phone["Phone browser"] -- "HTTP: page + REST API" --> web
    subgraph board["ESP32"]
        web["WebUi<br/>web server, mDNS"]
        main["main.cpp<br/>wires the modules"]
        prices["Prices<br/>what / where / when"]
        store["TradeStore<br/>LittleFS: trades, settings"]
        screen["Screen + Touch"]
        libs["lib/ - pure C++<br/>portfolio, parsers, JSON,<br/>formatting, market hours"]
        web --> main
        main --> prices & store & screen
        main --> libs
        prices --> libs
    end
    prices -- "HTTPS" --> apis["CoinGecko · gold-api · Twelve Data<br/>Yahoo Finance · Frankfurter"]
```

```
lib/        pure C++ (+ ArduinoJson), no Arduino code - unit-tested on the PC
  portfolio/   positions, FIFO lots, fees, ledger replay, valuation
  prices/      parsers of the price and symbol-search APIs
  storage/     trades and settings <-> JSON
  api/         JSON of the REST responses
  display/     text of the position lines
  format/      number formatting (1,234 / +5% / prices)
  market/      US / XETRA trading hours incl. daylight saving time
src/        ESP32 firmware: WiFi, time, HTTPS, screen, touch, web server
web/        the phone page (plain HTML / CSS / JS), built into the firmware
test/       desktop unit tests for everything in lib/
tools/      portfolio_cli - the same lib/ code as a PC program
scripts/    test runner, PC dev server
```

Design decisions:
- **Testable core.** Everything that can be wrong in a quiet way (FIFO, fees,
  currencies, parsing API responses, market hours) is in `lib/` and tested on
  the PC in seconds. `src/` is only glue to the hardware.
- **No blocking.** `loop()` never sleeps; it checks timers. At most one price
  request runs per pass, so taps and web requests are answered quickly.
- **API budgets.** US prices come from Twelve Data (800 free credits a day)
  only while the US market is open, plus one fetch after the close; the
  interval is sized to the number of symbols. European prices (Yahoo) are
  fetched only during XETRA hours.
- **Safe storage.** Files are written to a temporary file first and then
  renamed over the old one, so a power cut never leaves half a file.
- **Verified HTTPS.** Certificates are checked against the root CA bundle
  built into the ESP32 framework.

### Price sources

| Source | What | Refresh |
|---|---|---|
| [CoinGecko](https://www.coingecko.com/en/api) | BTC + all crypto positions (one request) | 60 s |
| [gold-api.com](https://gold-api.com) | gold, USD per troy ounce | 5 min |
| [Twelve Data](https://twelvedata.com) | SPY + US stocks (one request) | while the US market is open, interval from the credit budget |
| [Yahoo Finance](https://finance.yahoo.com) | European stocks / ETFs (`VWCE.DE`) | 5 min while XETRA is open |
| [Frankfurter](https://frankfurter.dev) | EUR/USD today and on trade dates | 1 h |

## Getting started

### 1. Tools
- [VS Code](https://code.visualstudio.com/) with the
  [PlatformIO](https://platformio.org/) extension.
- USB driver for the board's CH340 chip, if the board doesn't show up as a COM port.

### 2. Secrets
```bash
cp include/secrets.example.h include/secrets.h
```
Fill in `include/secrets.h` (it is ignored by git):
- `WIFI_SSID`, `WIFI_PASSWORD` - the ESP32 only supports **2.4 GHz** WiFi.
- `TWELVE_DATA_API_KEY` - free key from [twelvedata.com](https://twelvedata.com)
  (needed for US stock prices).
- `COINGECKO_API_KEY` - optional free "demo" key from CoinGecko; works without one.
- `STATIC_IP` (optional) - a fixed address for the board, so a bookmark on the
  phone keeps working; pick one outside the router's DHCP range.

### 3. Build and flash
```bash
pio run -t upload      # build & flash
pio device monitor     # serial log (115200 baud)
```
> On this board automatic reset into the bootloader doesn't work: **hold the
> BOOT button** while the upload shows `Connecting...`, then release it.

On the first start the board creates its (empty) file system by itself. The
web page is part of the firmware, so there is no separate file upload.

### 4. Use it
The bottom line of the display shows the address. On a phone in the same
WiFi open **`http://portfolio.local`** (some Android browsers don't support
`.local` names - use the IP address shown on the display instead).

## REST API

The board and the PC dev server implement the same API:

| Method | Path | |
|---|---|---|
| `GET` | `/api/trades` | all trades |
| `POST` | `/api/trades` | add a trade -> `201` + the trade with its id |
| `DELETE` | `/api/trades/{id}` | delete a trade -> `204` |
| `POST` | `/api/trades/import` | replace **all** trades with a backup (validated first) |
| `GET` | `/api/portfolio` | positions and totals with current prices |
| `GET` | `/api/search?type=STOCK&q=vwce` | symbol search (`STOCK` / `CRYPTO`) |
| `GET` / `PUT` | `/api/settings` | `{"hideAmounts": true}` |

A trade:
```json
{ "id": 1, "side": "BUY", "assetType": "STOCK", "symbol": "VWCE.DE",
  "name": "Vanguard FTSE All-World UCITS ETF", "priceId": "VWCE.DE",
  "qty": 10, "price": 150.5, "currency": "EUR", "date": "2026-11-23", "fee": 1.25 }
```
Errors are returned as plain text with a 4xx/5xx status, e.g.
`trade #5 (SELL 3 META on 2026-11-21): not enough quantity, only 2 held on that date`.

## Development without the board

Needs `g++` (on Windows e.g. [MSYS2](https://www.msys2.org/) UCRT64) and Git Bash.

```bash
./scripts/run_tests.sh     # all desktop unit tests (downloads ArduinoJson once)
./scripts/build_cli.sh     # builds build/portfolio_cli, used by the dev server
```
```powershell
# PC stand-in for the board: serves web/ and the same REST API,
# with the portfolio computed by the same C++ code (portfolio_cli).
powershell -ExecutionPolicy Bypass -File scripts/dev_server.ps1
# -> open http://localhost:8080/   (trades are kept in dev-data/, ignored by git)
```

## Limitations

- **No login.** Anyone on the home network can open the page and change the
  trades. Fine for a home network; don't expose the board to the internet.
- The phone talks to the board over plain **HTTP** (local network only).
  The board's own requests to the price APIs use verified HTTPS.
- The web server is synchronous: while the board fetches a price (0.5-2 s),
  a page request waits for it.
- Only USD and EUR are supported (e.g. London ETFs quoted in GBp are skipped).

## Troubleshooting

| Problem | Fix |
|---|---|
| `Wrong boot mode detected` on upload | hold BOOT during `Connecting...` |
| `No WiFi - check secrets.h (2.4 GHz only)` | check the SSID (watch for typographic apostrophes like `’`) and use a 2.4 GHz network; the serial log lists the networks the board can see |
| `portfolio.local` doesn't open | use the IP address from the display; make sure the phone is on the same WiFi and the URL starts with `http://` |
| `no price: XYZ` | the symbol isn't available from its source, or (US stocks) the Twelve Data key is missing / out of credits - see the serial log |
| colors are inverted | remove `TFT_INVERSION_ON` in `platformio.ini` (panels differ) |
| `file system damaged - see README` | the board never erases data by itself. If a backup exists: `pio run -t erase`, flash again, then **Import** the backup from the phone |

Make regular exports - the backup file is the only copy of the trades outside the board.

## Roadmap

- [x] **v0** – project setup, "Hello display"
- [x] **v1** – WiFi + live BTC price, verified HTTPS
- [x] **v2** – market watch: BTC, gold, stocks; refresh by market hours and API budget
- [x] **v3** – portfolio model: trade ledger, FIFO, fees, EUR at historical rates
- [x] **v4** – web UI served by the board: trades from the phone, search, backup, Hide
- [x] **v5** – multi-page display with touch navigation
- [ ] **v6** – polish
  - [x] creates its file system on the first start (no separate upload)
  - [x] documentation
  - [x] photos
  - [ ] ideas: GitHub Actions CI, firmware update over WiFi (OTA), WiFi setup from the phone

## License

[MIT](LICENSE)
