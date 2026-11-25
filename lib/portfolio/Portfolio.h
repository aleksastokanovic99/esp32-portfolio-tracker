// Portfolio core logic - pure C++, no Arduino dependencies.
// Compiles both on PC (for testing) and on ESP32.
//
// PnL is calculated using the FIFO (first in, first out) method:
//   - BUY  : adds a new "lot" (qty + price) to the end of the list
//   - SELL : consumes lots from the FRONT (oldest first); a lot can be
//            consumed partially. For each consumed part:
//              realised PnL += (sell_price - lot_price) * consumed_qty
//   - fees : a buy's commission is added to its lot's cost; a sell's
//            commission is subtracted from the realised PnL
//   - avg buy price  = weighted average of the REMAINING lots (display only)
//   - invested       = cost of the remaining lots
//   - unrealised PnL = market value - invested
//
// Currencies:
//   Each position lives in its own currency (the one it was traded in), and
//   ALSO tracks every lot's cost in EUR, converted at the EUR/USD rate on the
//   lot's purchase date (historical rate). This way EUR totals include the
//   gains/losses caused by exchange rate movements:
//     invested (EUR)   = sum of the remaining lots' EUR cost
//     value (EUR)      = qty * current price, converted at TODAY's rate
//     unrealised (EUR) = value (EUR) - invested (EUR)
//     realised (EUR)   = sale proceeds at the sale day's rate - consumed lots' EUR cost
//   realised %         = realised PnL / cost of the consumed (sold) lots

#pragma once

#include <string>
#include <vector>

enum class Currency { USD, EUR };

// One purchase that is (partly) still held.
struct Lot {
    double qty;       // remaining quantity of this purchase
    double price;     // buy price in the position's currency
    double priceEur;  // buy price in EUR, at the rate of the purchase date
};

// A single holding, identified by a unique id (e.g. "AAPL", "bitcoin", "XAU").
class Position {
public:
    Position(const std::string& id, Currency currency);

    // Records a trade. `usdPerEur` is the EUR/USD rate on the trade date
    // (how many USD one EUR bought). It is required for USD positions and
    // ignored for EUR positions.
    // `fee` is the broker commission for the whole trade, in the position's
    // currency (optional, >= 0):
    //   buy  : added to the lot's cost  -> lot price = price + fee / qty
    //          (the same "avg price incl. commissions" brokers like IBKR show)
    //   sell : subtracted from the realised PnL (net result of the sale)
    // Returns false for invalid input, or (sell) if qty > held quantity.
    bool buy(double qty, double price, double usdPerEur, double fee = 0.0);
    bool sell(double qty, double price, double usdPerEur, double fee = 0.0);

    void setCurrentPrice(double price) { currentPrice_ = price; }

    const std::string& id() const { return id_; }
    Currency currency() const { return currency_; }
    double quantity() const;
    double currentPrice() const { return currentPrice_; }

    // Remaining lots, oldest first.
    const std::vector<Lot>& lots() const { return lots_; }

    // False until a current price is set (e.g. the price API failed).
    // Without a price the position is valued at its cost basis, so it
    // shows 0 unrealised PnL instead of a fake -100% loss.
    bool hasCurrentPrice() const { return currentPrice_ > 0.0; }

    // In the position's own currency:
    double avgBuyPrice() const;    // weighted average of the remaining lots
    double realisedPnl() const { return realisedPnl_; }
    // Cost of everything sold so far (the consumed lots) - the base of the
    // realised PnL percentage: realisedPnl / realisedCost.
    double realisedCost() const { return realisedCost_; }
    double invested() const;       // cost of the remaining lots
    double marketValue() const;    // qty * current price (cost basis if no price)
    double unrealisedPnl() const;  // marketValue - invested

    // In EUR, using historical rates from the purchase dates:
    double avgBuyPriceEur() const;
    double realisedPnlEur() const { return realisedPnlEur_; }
    double realisedCostEur() const { return realisedCostEur_; }
    double investedEur() const;    // EUR cost of the remaining lots

private:
    // Converts a price in the position's currency to EUR at the given rate.
    // Returns <= 0 if the rate is missing for a USD position.
    double priceInEur(double price, double usdPerEur) const;

    std::string id_;
    Currency currency_;
    std::vector<Lot> lots_;  // oldest first
    double currentPrice_ = 0.0;
    double realisedPnl_ = 0.0;
    double realisedPnlEur_ = 0.0;
    double realisedCost_ = 0.0;
    double realisedCostEur_ = 0.0;
};

// Collection of positions plus portfolio-wide totals (in EUR).
class Portfolio {
public:
    // Creates the position if it does not exist yet.
    // Fails if the id already exists with a different currency.
    bool buy(const std::string& id, Currency currency, double qty, double price,
             double usdPerEur, double fee = 0.0);
    bool sell(const std::string& id, double qty, double price, double usdPerEur,
              double fee = 0.0);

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
    double totalRealisedCostEur() const;  // EUR cost of everything sold
    double totalUnrealisedPnlEur() const;

private:
    Position* findMutable(const std::string& id);

    std::vector<Position> positions_;
    double usdPerEur_ = 0.0;  // 0 = not set yet
};
