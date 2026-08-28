#include "arth/accounting/portfolio.hpp"

#include <algorithm>
#include <cmath>

namespace arth {

namespace {
inline Money weighted_avg(long double a_qty, Money a_price, long double b_qty, Money b_price) {
    if (static_cast<long double>(a_qty) + b_qty <= 0.0L) return 0;
    return static_cast<Money>(
        std::llround((a_qty * a_price + b_qty * b_price) / (a_qty + b_qty)));
}
inline void realize(Position& pos, Money& total, Money gain) {
    pos.realized_pnl_paise += gain;
    total += gain;
}
}  // namespace

void Portfolio::set_last_price(const std::string& symbol, Money price_paise) {
    positions_[symbol].last_price_paise = price_paise;
}

void Portfolio::apply_fill(const Fill& fill) {
    auto& pos = positions_[fill.symbol];
    pos.symbol = fill.symbol;
    pos.last_price_paise = pos.last_price_paise == 0 ? fill.price_paise : pos.last_price_paise;

    const int64_t qty = fill.quantity;
    if (fill.side == Side::BUY) {
        if (pos.quantity < 0) {
            // Covering part or all of an open short.
            const int64_t close = std::min<int64_t>(qty, -pos.quantity);
            if (close > 0) {
                const Money gain = static_cast<Money>(close) * (pos.avg_price_paise - fill.price_paise);
                realize(pos, realized_total_paise_, gain);
                pos.quantity += close;
            }
            const int64_t rem = qty - close;
            if (rem > 0) {  // fresh long opened beyond the short.
                pos.quantity = rem;
                pos.avg_price_paise = fill.price_paise;
            }
        } else {
            pos.avg_price_paise = weighted_avg(pos.quantity, pos.avg_price_paise,
                                               qty, fill.price_paise);
            pos.quantity += qty;
        }
    } else {  // SELL
        if (pos.quantity > 0) {
            // Closing part or all of an open long.
            const int64_t close = std::min<int64_t>(qty, pos.quantity);
            if (close > 0) {
                const Money gain = static_cast<Money>(close) * (fill.price_paise - pos.avg_price_paise);
                realize(pos, realized_total_paise_, gain);
                pos.quantity -= close;
            }
            const int64_t rem = qty - close;
            if (rem > 0) {  // fresh short opened beyond the long.
                pos.quantity = -rem;
                pos.avg_price_paise = fill.price_paise;
            }
        } else {
            pos.avg_price_paise = weighted_avg(-pos.quantity, pos.avg_price_paise,
                                               qty, fill.price_paise);
            pos.quantity -= qty;
        }
    }
}

Money Portfolio::open_pnl_paise() const {
    Money total = 0;
    for (const auto& [sym, pos] : positions_) {
        const Money px = pos.last_price_paise > 0 ? pos.last_price_paise : pos.avg_price_paise;
        total += static_cast<Money>(pos.quantity) * (px - pos.avg_price_paise);
    }
    return total;
}

Money Portfolio::mark_to_market_pnl_paise() const {
    return realized_pnl_paise() + open_pnl_paise();
}

Money Portfolio::total_open_notional_paise() const {
    Money total = 0;
    for (const auto& [sym, pos] : positions_) {
        total += std::llabs(pos.quantity) * pos.avg_price_paise;
    }
    return total;
}

Money Portfolio::total_open_quantity() const {
    Money total = 0;
    for (const auto& [sym, pos] : positions_) {
        total += std::llabs(pos.quantity);
    }
    return total;
}

size_t Portfolio::open_symbols() const {
    size_t n = 0;
    for (const auto& [sym, pos] : positions_) {
        if (pos.quantity != 0) ++n;
    }
    return n;
}

}  // namespace arth