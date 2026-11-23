// Portfolio core logic - pure C++, no Arduino dependencies.
// Compiles both on PC (for testing) and on ESP32.
//
// PnL is calculated using the AVERAGE COST method:
//   - BUY  : new avg = (old_qty * old_avg + qty * price) / (old_qty + qty)
//   - SELL : realised PnL += (sell_price - avg) * qty, avg stays the same
//   - unrealised PnL = (current_price - avg) * qty
//
// Currencies:
//   Each position lives in its own currency (the one it was bought in).
//   Per-position values are in that currency; portfolio totals are in EUR,
//   converted using the current EUR/USD rate.
//   Simplification: USD amounts are converted at TODAY's rate, so gains or
//   losses caused purely by FX movements are not tracked separately.

#pragma once

#include <string>
#include <vector>

enum class Currency { USD, EUR };

// A single holding, e.g. "BTC" or "AAPL".
class Position {
public:
    Position(const std::string& symbol, Currency currency);

    // Records a purchase. Returns false for invalid input (qty/price <= 0).
    bool buy(double qty, double price);

    // Records a sale. Returns false if qty > held quantity or input is invalid.
    bool sell(double qty, double price);

    void setCurrentPrice(double price) { currentPrice_ = price; }

    const std::string& symbol() const { return symbol_; }
    Currency currency() const { return currency_; }
    double quantity() const { return quantity_; }
    double avgBuyPrice() const { return avgBuyPrice_; }
    double currentPrice() const { return currentPrice_; }
    double realisedPnl() const { return realisedPnl_; }

    // All values below are in the position's own currency.
    double invested() const;       // cost basis of what we still hold: qty * avg
    double marketValue() const;    // qty * current price
    double unrealisedPnl() const;  // marketValue - invested

private:
    std::string symbol_;
    Currency currency_;
    double quantity_ = 0.0;
    double avgBuyPrice_ = 0.0;
    double currentPrice_ = 0.0;
    double realisedPnl_ = 0.0;
};

// Collection of positions plus portfolio-wide totals (in EUR).
class Portfolio {
public:
    // Creates the position if it does not exist yet.
    // Fails if the symbol already exists with a different currency.
    bool buy(const std::string& symbol, Currency currency, double qty, double price);
    bool sell(const std::string& symbol, double qty, double price);

    // Returns false if we don't hold this symbol.
    bool setCurrentPrice(const std::string& symbol, double price);

    // How many USD one EUR buys (e.g. 1.09). Returns false if rate <= 0.
    bool setEurUsdRate(double usdPerEur);
    bool hasFxRate() const { return usdPerEur_ > 0.0; }

    // Converts an amount in the given currency to EUR.
    // Totals are only meaningful when hasFxRate() is true.
    double toEur(double amount, Currency currency) const;

    // Returns nullptr if not found.
    const Position* find(const std::string& symbol) const;
    const std::vector<Position>& positions() const { return positions_; }

    double totalInvestedEur() const;
    double totalValueEur() const;
    double totalRealisedPnlEur() const;
    double totalUnrealisedPnlEur() const;

private:
    Position* findMutable(const std::string& symbol);

    std::vector<Position> positions_;
    double usdPerEur_ = 0.0;  // 0 = not set yet
};
