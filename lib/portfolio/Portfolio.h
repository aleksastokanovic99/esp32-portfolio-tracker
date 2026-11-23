// Portfolio core logic - pure C++, no Arduino dependencies.
// Compiles both on PC (for testing) and on ESP32.
//
// PnL is calculated using the AVERAGE COST method:
//   - BUY  : new avg = (old_qty * old_avg + qty * price) / (old_qty + qty)
//   - SELL : realised PnL += (sell_price - avg) * qty, avg stays the same
//   - unrealised PnL = (current_price - avg) * qty

#pragma once

#include <string>
#include <vector>

// A single holding, e.g. "BTC" or "AAPL".
class Position {
public:
    explicit Position(const std::string& symbol);

    // Records a purchase. Returns false for invalid input (qty/price <= 0).
    bool buy(double qty, double price);

    // Records a sale. Returns false if qty > held quantity or input is invalid.
    bool sell(double qty, double price);

    void setCurrentPrice(double price) { currentPrice_ = price; }

    const std::string& symbol() const { return symbol_; }
    double quantity() const { return quantity_; }
    double avgBuyPrice() const { return avgBuyPrice_; }
    double currentPrice() const { return currentPrice_; }
    double realisedPnl() const { return realisedPnl_; }

    double invested() const;       // cost basis of what we still hold: qty * avg
    double marketValue() const;    // qty * current price
    double unrealisedPnl() const;  // marketValue - invested

private:
    std::string symbol_;
    double quantity_ = 0.0;
    double avgBuyPrice_ = 0.0;
    double currentPrice_ = 0.0;
    double realisedPnl_ = 0.0;
};

// Collection of positions plus portfolio-wide totals.
class Portfolio {
public:
    // Creates the position if it does not exist yet.
    bool buy(const std::string& symbol, double qty, double price);
    bool sell(const std::string& symbol, double qty, double price);

    // Returns false if we don't hold this symbol.
    bool setCurrentPrice(const std::string& symbol, double price);

    // Returns nullptr if not found.
    const Position* find(const std::string& symbol) const;
    const std::vector<Position>& positions() const { return positions_; }

    double totalInvested() const;
    double totalValue() const;
    double totalRealisedPnl() const;
    double totalUnrealisedPnl() const;

private:
    Position* findMutable(const std::string& symbol);

    std::vector<Position> positions_;
};
