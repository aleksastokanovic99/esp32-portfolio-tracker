#include "Portfolio.h"

// Quantities are doubles (e.g. 0.05 BTC), so after selling everything
// we may be left with something like 1e-17 instead of exactly 0.
static const double kQtyEpsilon = 1e-9;

// ---------------- Position ----------------

Position::Position(const std::string& symbol, Currency currency)
    : symbol_(symbol), currency_(currency) {}

bool Position::buy(double qty, double price) {
    if (qty <= 0.0 || price <= 0.0) {
        return false;
    }
    double totalCost = quantity_ * avgBuyPrice_ + qty * price;
    quantity_ += qty;
    avgBuyPrice_ = totalCost / quantity_;
    return true;
}

bool Position::sell(double qty, double price) {
    if (qty <= 0.0 || price <= 0.0 || qty > quantity_ + kQtyEpsilon) {
        return false;
    }
    realisedPnl_ += (price - avgBuyPrice_) * qty;
    quantity_ -= qty;

    if (quantity_ < kQtyEpsilon) {
        // Position fully closed - reset so the next buy starts fresh.
        quantity_ = 0.0;
        avgBuyPrice_ = 0.0;
    }
    return true;
}

double Position::invested() const {
    return quantity_ * avgBuyPrice_;
}

double Position::marketValue() const {
    return quantity_ * currentPrice_;
}

double Position::unrealisedPnl() const {
    return marketValue() - invested();
}

// ---------------- Portfolio ----------------

Position* Portfolio::findMutable(const std::string& symbol) {
    for (Position& p : positions_) {
        if (p.symbol() == symbol) {
            return &p;
        }
    }
    return nullptr;
}

const Position* Portfolio::find(const std::string& symbol) const {
    for (const Position& p : positions_) {
        if (p.symbol() == symbol) {
            return &p;
        }
    }
    return nullptr;
}

bool Portfolio::buy(const std::string& symbol, Currency currency, double qty, double price) {
    Position* p = findMutable(symbol);
    if (p == nullptr) {
        // Validate before creating, so a bad trade doesn't leave an empty position.
        if (qty <= 0.0 || price <= 0.0) {
            return false;
        }
        positions_.emplace_back(symbol, currency);
        p = &positions_.back();
    } else if (p->currency() != currency) {
        // Mixing currencies would make the average price meaningless.
        return false;
    }
    return p->buy(qty, price);
}

bool Portfolio::sell(const std::string& symbol, double qty, double price) {
    Position* p = findMutable(symbol);
    return p != nullptr && p->sell(qty, price);
}

bool Portfolio::setCurrentPrice(const std::string& symbol, double price) {
    Position* p = findMutable(symbol);
    if (p == nullptr) {
        return false;
    }
    p->setCurrentPrice(price);
    return true;
}

bool Portfolio::setEurUsdRate(double usdPerEur) {
    if (usdPerEur <= 0.0) {
        return false;
    }
    usdPerEur_ = usdPerEur;
    return true;
}

double Portfolio::toEur(double amount, Currency currency) const {
    if (currency == Currency::EUR) {
        return amount;
    }
    // USD -> EUR. Without a rate we can't convert, so contribute nothing.
    return hasFxRate() ? amount / usdPerEur_ : 0.0;
}

double Portfolio::totalInvestedEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += toEur(p.invested(), p.currency());
    return sum;
}

double Portfolio::totalValueEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += toEur(p.marketValue(), p.currency());
    return sum;
}

double Portfolio::totalRealisedPnlEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += toEur(p.realisedPnl(), p.currency());
    return sum;
}

double Portfolio::totalUnrealisedPnlEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += toEur(p.unrealisedPnl(), p.currency());
    return sum;
}
