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

bool Position::buy(double qty, double price, double usdPerEur, double fee) {
    if (qty <= 0.0 || price <= 0.0 || fee < 0.0) {
        return false;
    }
    // The commission is part of what the shares cost.
    double costPrice = price + fee / qty;
    double costPriceEur = priceInEur(costPrice, usdPerEur);
    if (costPriceEur <= 0.0) {
        return false;  // USD trade without a rate
    }
    // Every buy is its own lot, kept in purchase order.
    lots_.push_back(Lot{qty, costPrice, costPriceEur});
    return true;
}

bool Position::sell(double qty, double price, double usdPerEur, double fee) {
    double priceEur = priceInEur(price, usdPerEur);
    if (qty <= 0.0 || price <= 0.0 || fee < 0.0 || priceEur <= 0.0 ||
        qty > quantity() + kQtyEpsilon) {
        return false;
    }
    // The commission reduces what the sale brought in.
    realisedPnl_ -= fee;
    realisedPnlEur_ -= priceInEur(fee, usdPerEur);

    // FIFO: take from the oldest lot first, moving to the next one when it
    // runs out. The last lot touched may be consumed only partially.
    double remaining = qty;
    size_t used = 0;  // number of lots fully consumed (removed below)
    while (remaining > kQtyEpsilon && used < lots_.size()) {
        Lot& lot = lots_[used];
        double take = remaining < lot.qty ? remaining : lot.qty;
        realisedPnl_ += (price - lot.price) * take;
        realisedPnlEur_ += (priceEur - lot.priceEur) * take;
        realisedCost_ += lot.price * take;
        realisedCostEur_ += lot.priceEur * take;
        lot.qty -= take;
        remaining -= take;
        if (lot.qty < kQtyEpsilon) {
            ++used;  // lot is empty (or only a rounding leftover)
        }
    }
    lots_.erase(lots_.begin(), lots_.begin() + used);
    return true;
}

double Position::quantity() const {
    double sum = 0.0;
    for (const Lot& lot : lots_) sum += lot.qty;
    return sum;
}

double Position::invested() const {
    double sum = 0.0;
    for (const Lot& lot : lots_) sum += lot.qty * lot.price;
    return sum;
}

double Position::investedEur() const {
    double sum = 0.0;
    for (const Lot& lot : lots_) sum += lot.qty * lot.priceEur;
    return sum;
}

double Position::avgBuyPrice() const {
    double qty = quantity();
    return qty > 0.0 ? invested() / qty : 0.0;
}

double Position::avgBuyPriceEur() const {
    double qty = quantity();
    return qty > 0.0 ? investedEur() / qty : 0.0;
}

double Position::marketValue() const {
    return hasCurrentPrice() ? quantity() * currentPrice_ : invested();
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
                    double usdPerEur, double fee) {
    Position* p = findMutable(id);
    if (p == nullptr) {
        // Try the trade on a temporary position first, so an invalid trade
        // doesn't leave an empty position behind.
        Position fresh(id, currency);
        if (!fresh.buy(qty, price, usdPerEur, fee)) {
            return false;
        }
        positions_.push_back(fresh);
        return true;
    }
    if (p->currency() != currency) {
        // Mixing currencies would make the average price meaningless.
        return false;
    }
    return p->buy(qty, price, usdPerEur, fee);
}

bool Portfolio::sell(const std::string& id, double qty, double price, double usdPerEur,
                     double fee) {
    Position* p = findMutable(id);
    return p != nullptr && p->sell(qty, price, usdPerEur, fee);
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

double Portfolio::totalRealisedCostEur() const {
    double sum = 0.0;
    for (const Position& p : positions_) sum += p.realisedCostEur();
    return sum;
}
