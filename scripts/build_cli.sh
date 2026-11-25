#!/usr/bin/env bash
# Builds build/portfolio_cli.exe, used by the dev server (scripts/dev_server.ps1).
# Usage (from the project root, in Git Bash): ./scripts/build_cli.sh

set -e
cd "$(dirname "$0")/.."
export PATH="/c/msys64/ucrt64/bin:$PATH"

# Same ArduinoJson download as run_tests.sh.
ARDUINOJSON_VERSION="7.4.3"
DEPS="build/deps"
mkdir -p "$DEPS"
if [ ! -f "$DEPS/ArduinoJson.h" ]; then
    echo "Downloading ArduinoJson $ARDUINOJSON_VERSION..."
    curl -sSL -o "$DEPS/ArduinoJson.h" \
        "https://github.com/bblanchon/ArduinoJson/releases/download/v$ARDUINOJSON_VERSION/ArduinoJson-v$ARDUINOJSON_VERSION.h"
fi

# -static: bundle the C++ runtime into the .exe, so it runs from PowerShell
# even when the MSYS2 DLLs are not on the Windows PATH.
g++ -std=c++17 -Wall -Wextra -O2 -static \
    -Ilib/portfolio -Ilib/storage -Ilib/api -I"$DEPS" \
    lib/portfolio/Portfolio.cpp lib/portfolio/Ledger.cpp lib/portfolio/Valuation.cpp \
    lib/storage/TradeJson.cpp lib/api/ApiJson.cpp \
    tools/portfolio_cli/main.cpp -o build/portfolio_cli

echo "Built build/portfolio_cli"
