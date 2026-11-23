// Portfolio core logic - pure C++, no Arduino dependencies.
// Compiles both on PC (for testing) and on ESP32.
//
// PnL is calculated using the AVERAGE COST method:
//   - BUY  : new avg = (old_qty * old_avg + qty * price) / (old_qty + qty)
//   - SELL : realised PnL += (sell_price - avg) * qty, avg stays the same
//   - unrealised PnL = (current_price - avg) * qty
//
// Currencies:
//   Each position lives in its own currency (the one it was traded in), and
//   ALSO tracks its cost basis in EUR, converted at the EUR/USD rate on the
//   date of each trade (historical rate). This way EUR totals include the
//   gains/losses caused by exchange rate movements:
//     invested (EUR)   = qty * avg buy price in EUR (historical rates)
//     value (EUR)      = qty * current price, converted at TODAY's rate
//     unrealised (EUR) = value (EUR) - invested (EUR)
//     realised (EUR)   = each sale's proceeds at that day's rate - EUR cost

#pragma once

#include <string>
#include <vector>

enum class Currency { USD, EUR };

// A single holding, identified by a unique id (e.g. "AAPL", "bitcoin", "XAU").
class Position {
public:
    Position(const std::string& id, Currency currency);

    // Records a trade. `usdPerEur` is the EUR/USD rate on the trade date
    // (how many USD one EUR bought). It is required for USD positions and
    // ignored for EUR positions.
    // Returns false for invalid input, or (sell) if qty > held quantity.
    bool buy(double qty, double price, double usdPerEur);
    bool sell(double qty, double price, double usdPerEur);

    void setCurrentPrice(double price) { currentPrice_ = price; }

    const std::string& id() const { return id_; }
    Currency currency() const { return currency_; }
    double quantity() const { return quantity_; }
    double currentPrice() const { return currentPrice_; }

    // False until a current price is set (e.g. the price API failed).
    // Without a price the position is valued at its cost basis, so it
    // shows 0 unrealised PnL instead of a fake -100% loss.
    bool hasCurrentPrice() const { return currentPrice_ > 0.0; }

    // In the position's own currency:
    double avgBuyPrice() const { return avgBuyPrice_; }
    double realisedPnl() const { return realisedPnl_; }
    double invested() const;       // cost basis of what we still hold: qty * avg
    double marketValue() const;    // qty * current price (cost basis if no price)
    double unrealisedPnl() const;  // marketValue - invested

    // In EUR, using historical rates from the trade dates:
    double avgBuyPriceEur() const { return avgBuyPriceEur_; }
    double realisedPnlEur() const { return realisedPnlEur_; }
    double investedEur() const;    // qty * avg in EUR

private:
    // Converts a price in the position's currency to EUR at the given rate.
    // Returns <= 0 if the rate is missing for a USD position.
    double priceInEur(double price, double usdPerEur) const;

    std::string id_;
    Currency currency_;
    double quantity_ = 0.0;
    double avgBuyPrice_ = 0.0;
    double avgBuyPriceEur_ = 0.0;
    double currentPrice_ = 0.0;
    double realisedPnl_ = 0.0;
    double realisedPnlEur_ = 0.0;
};

// Collection of positions plus portfolio-wide totals (in EUR).
class Portfolio {
public:
    // Creates the position if it does not exist yet.
    // Fails if the id already exists with a different currency.
    bool buy(const std::string& id, Currency currency, double qty, double price,
             double usdPerEur);
    bool sell(const std::string& id, double qty, double price, double usdPerEur);

    // Returns false if we don't hold this id.
    bool setCurrentPrice(const std::string& id, double price);

    // TODAY's rate: how many USD one EUR buys (e.g. 1.09). Returns false if <= 0.
    bool setEurUsdRate(double usdPerEur);
    bool hasFxRate() const { return usdPerEur_ > 0.0; }

    double usdPerEur() const { return usdPerEur_; }

    // Converts an amount to EUR at today's rate.
    // Totals are only meaningful when hasFxRate() is true.
    double toEur(double amount, Currency currency) const;

    // One position's value / unrealised PnL in EUR (today's rate for the
    // value, historical rates for the cost basis).
    double valueEur(const Position& p) const;
    double unrealisedPnlEur(const Position& p) const;

    // Returns nullptr if not found.
    const Position* find(const std::string& id) const;
    const std::vector<Position>& positions() const { return positions_; }

    double totalInvestedEur() const;
    double totalValueEur() const;
    double totalRealisedPnlEur() const;
    double totalUnrealisedPnlEur() const;

private:
    Position* findMutable(const std::string& id);

    std::vector<Position> positions_;
    double usdPerEur_ = 0.0;  // 0 = not set yet
};
