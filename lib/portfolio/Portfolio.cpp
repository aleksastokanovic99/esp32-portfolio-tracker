#include "Portfolio.h"

// Quantities are doubles (e.g. 0.05 BTC), so after selling everything
// we may be left with something like 1e-17 instead of exactly 0.
static const double kQtyEpsilon = 1e-9;

// ---------------- Position ----------------

Position::Position(const std::string& id, Currency currency)
    : id_(id), currency_(currency) {}

double Position::priceInEur(double price, double usdPerEur) const {
    if (currency_ == Currency::EUR) {
        return price;
    }
    return usdPerEur > 0.0 ? price / usdPerEur : 0.0;
}

bool Position::buy(double qty, double price, double usdPerEur) {
    double priceEur = priceInEur(price, usdPerEur);
    if (qty <= 0.0 || price <= 0.0 || priceEur <= 0.0) {
        return false;
    }
    // Same weighted-average formula, once in our currency and once in EUR.
    double newQty = quantity_ + qty;
    avgBuyPrice_ = (quantity_ * avgBuyPrice_ + qty * price) / newQty;
    avgBuyPriceEur_ = (quantity_ * avgBuyPriceEur_ + qty * priceEur) / newQty;
    quantity_ = newQty;
    return true;
}

bool Position::sell(double qty, double price, double usdPerEur) {
    double priceEur = priceInEur(price, usdPerEur);
    if (qty <= 0.0 || price <= 0.0 || priceEur <= 0.0 || qty > quantity_ + kQtyEpsilon) {
        return false;
    }
    realisedPnl_ += (price - avgBuyPrice_) * qty;
    realisedPnlEur_ += (priceEur - avgBuyPriceEur_) * qty;
    quantity_ -= qty;

    if (quantity_ < kQtyEpsilon) {
        // Position fully closed - reset so the next buy starts fresh.
        quantity_ = 0.0;
        avgBuyPrice_ = 0.0;
        avgBuyPriceEur_ = 0.0;
    }
    return true;
}

double Position::invested() const {
    return quantity_ * avgBuyPrice_;
}

double Position::investedEur() const {
    return quantity_ * avgBuyPriceEur_;
}

double Position::marketValue() const {
    return hasCurrentPrice() ? quantity_ * currentPrice_ : invested();
}

double Position::unrealisedPnl() const {
    return marketValue() - invested();
}

// ---------------- Portfolio ----------------

Position* Portfolio::findMutable(const std::string& id) {
    for (Position& p : positions_) {
        if (p.id() == id) {
            return &p;
        }
    }
    return nullptr;
}

const Position* Portfolio::find(const std::string& id) const {
    for (const Position& p : positions_) {
        if (p.id() == id) {
            return &p;
        }
    }
    return nullptr;
}

bool Portfolio::buy(const std::string& id, Currency currency, double qty, double price,
                    double usdPerEur) {
    Position* p = findMutable(id);
    if (p == nullptr) {
        // Try the trade on a temporary position first, so an invalid trade
        // doesn't leave an empty position behind.
        Position fresh(id, currency);
        if (!fresh.buy(qty, price, usdPerEur)) {
            return false;
        }
        positions_.push_back(fresh);
        return true;
    }
    if (p->currency() != currency) {
        // Mixing currencies would make the average price meaningless.
        return false;
    }
    return p->buy(qty, price, usdPerEur);
}

bool Portfolio::sell(const std::string& id, double qty, double price, double usdPerEur) {
    Position* p = findMutable(id);
    return p != nullptr && p->sell(qty, price, usdPerEur);
}

bool Portfolio::setCurrentPrice(const std::string& id, double price) {
    Position* p = findMutable(id);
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

double Portfolio::valueEur(const Position& p) const {
    // No price -> use the EUR cost basis, so unrealised PnL is exactly 0.
    return p.hasCurrentPrice() ? toEur(p.marketValue(), p.currency()) : p.investedEur();
}

double Portfolio::unrealisedPnlEur(const Position& p) const {
    return valueEur(p) - p.investedEur();
}

double Portfolio::totalInvestedEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += p.investedEur();
    return sum;
}

double Portfolio::totalValueEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += valueEur(p);
    return sum;
}

double Portfolio::totalRealisedPnlEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += p.realisedPnlEur();
    return sum;
}

double Portfolio::totalUnrealisedPnlEur() const {
    return totalValueEur() - totalInvestedEur();
}
