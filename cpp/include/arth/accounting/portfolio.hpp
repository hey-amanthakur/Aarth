#pragma once

#include "arth/order.hpp"
#include "arth/types.hpp"

#include <map>
#include <string>

namespace arth {

// Position in a single symbol with average-cost accounting.
struct Position {
    std::string symbol;
    int64_t quantity = 0;              // +ve long, -ve short
    Money avg_price_paise = 0;         // average open price
    Money realized_pnl_paise = 0;      // realised P&L
    Money last_price_paise = 0;        // last mark for MTM
};

// Invariant guaranteed after every fill:
//   position.quantity == sum(buy_qty) - sum(sell_qty)
class Portfolio {
public:
    void apply_fill(const Fill& fill);
    void set_last_price(const std::string& symbol, Money price_paise);

    const Position* position(const std::string& symbol) const {
        auto it = positions_.find(symbol);
        return it == positions_.end() ? nullptr : &it->second;
    }
    Money realized_pnl_paise() const { return realized_total_paise_; }

    // Mark-to-market P&L: realised + unrealised on open positions.
    Money mark_to_market_pnl_paise() const;
    Money open_pnl_paise() const;
    Money total_open_notional_paise() const;
    Money total_open_quantity() const;
    size_t open_symbols() const;
    std::map<std::string, Position> snapshot() const { return positions_; }

    void reset() {
        positions_.clear();
        realized_total_paise_ = 0;
    }

private:
    std::map<std::string, Position> positions_;
    Money realized_total_paise_ = 0;
};

}  // namespace arth