#!/usr/bin/env bash
# Builds and runs all desktop unit tests (no ESP32 needed).
# Usage (from the project root, in Git Bash): ./scripts/run_tests.sh
#
# Requires g++ (e.g. MSYS2 on Windows). ArduinoJson is a single header that
# is downloaded once into build/deps (build/ is ignored by git).

set -e
cd "$(dirname "$0")/.."

# MSYS2 default location on Windows - harmless if it doesn't exist.
export PATH="/c/msys64/ucrt64/bin:$PATH"

ARDUINOJSON_VERSION="7.4.3"
DEPS="build/deps"
mkdir -p "$DEPS"
if [ ! -f "$DEPS/ArduinoJson.h" ]; then
    echo "Downloading ArduinoJson $ARDUINOJSON_VERSION..."
    curl -sSL -o "$DEPS/ArduinoJson.h" \
        "https://github.com/bblanchon/ArduinoJson/releases/download/v$ARDUINOJSON_VERSION/ArduinoJson-v$ARDUINOJSON_VERSION.h"
fi

CXXFLAGS="-std=c++17 -Wall -Wextra -Ilib/portfolio -Ilib/prices -Ilib/storage -Ilib/market -Ilib/format -Ilib/display -Ilib/api -I$DEPS"

echo "=== test_portfolio"
g++ $CXXFLAGS lib/portfolio/Portfolio.cpp test/test_portfolio/test_main.cpp -o build/test_portfolio
./build/test_portfolio

echo
echo "=== test_ledger"
g++ $CXXFLAGS lib/portfolio/Portfolio.cpp lib/portfolio/Ledger.cpp test/test_ledger/test_main.cpp -o build/test_ledger
./build/test_ledger

echo
echo "=== test_prices"
g++ $CXXFLAGS lib/prices/PriceParsers.cpp test/test_prices/test_main.cpp -o build/test_prices
./build/test_prices

echo
echo "=== test_storage"
g++ $CXXFLAGS lib/portfolio/Portfolio.cpp lib/portfolio/Ledger.cpp lib/storage/TradeJson.cpp lib/storage/SettingsJson.cpp test/test_storage/test_main.cpp -o build/test_storage
./build/test_storage

echo
echo "=== test_valuation"
g++ $CXXFLAGS lib/portfolio/Portfolio.cpp lib/portfolio/Ledger.cpp lib/portfolio/Valuation.cpp test/test_valuation/test_main.cpp -o build/test_valuation
./build/test_valuation

echo
echo "=== test_market"
g++ $CXXFLAGS lib/market/MarketHours.cpp test/test_market/test_main.cpp -o build/test_market
./build/test_market

echo
echo "=== test_format"
g++ $CXXFLAGS lib/format/NumberFormat.cpp test/test_format/test_main.cpp -o build/test_format
./build/test_format

echo
echo "=== test_display"
g++ $CXXFLAGS lib/portfolio/Portfolio.cpp lib/portfolio/Ledger.cpp lib/portfolio/Valuation.cpp \
    lib/format/NumberFormat.cpp lib/display/PositionList.cpp test/test_display/test_main.cpp \
    -o build/test_display
./build/test_display

echo
echo "=== test_api"
g++ $CXXFLAGS lib/portfolio/Portfolio.cpp lib/portfolio/Ledger.cpp lib/portfolio/Valuation.cpp \
    lib/api/ApiJson.cpp test/test_api/test_main.cpp -o build/test_api
./build/test_api

echo
echo "=== test_search"
g++ $CXXFLAGS lib/prices/SymbolSearch.cpp test/test_search/test_main.cpp -o build/test_search
./build/test_search
