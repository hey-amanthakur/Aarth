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

// Abstraction over position/portfolio accounting. High-level execution
// components (the trade gateway) depend on this interface rather than the
// concrete Portfolio, so accounting can be swapped or faked in tests (DIP).
class IPortfolio {
public:
    virtual ~IPortfolio() = default;

    virtual void apply_fill(const Fill& fill) = 0;
    virtual void set_last_price(const std::string& symbol, Money price_paise) = 0;

    virtual const Position* position(const std::string& symbol) const = 0;
    virtual Money realized_pnl_paise() const = 0;

    // Mark-to-market P&L: realised + unrealised on open positions.
    virtual Money mark_to_market_pnl_paise() const = 0;
    virtual Money open_pnl_paise() const = 0;
    virtual Money total_open_notional_paise() const = 0;
    virtual Money total_open_quantity() const = 0;
    virtual size_t open_symbols() const = 0;
    virtual std::map<std::string, Position> snapshot() const = 0;
};

// Invariant guaranteed after every fill:
//   position.quantity == sum(buy_qty) - sum(sell_qty)
class Portfolio : public IPortfolio {
public:
    void apply_fill(const Fill& fill) override;
    void set_last_price(const std::string& symbol, Money price_paise) override;

    const Position* position(const std::string& symbol) const override {
        auto it = positions_.find(symbol);
        return it == positions_.end() ? nullptr : &it->second;
    }
    Money realized_pnl_paise() const override { return realized_total_paise_; }

    // Mark-to-market P&L: realised + unrealised on open positions.
    Money mark_to_market_pnl_paise() const override;
    Money open_pnl_paise() const override;
    Money total_open_notional_paise() const override;
    Money total_open_quantity() const override;
    size_t open_symbols() const override;
    std::map<std::string, Position> snapshot() const override { return positions_; }

    void reset() {
        positions_.clear();
        realized_total_paise_ = 0;
    }

private:
    std::map<std::string, Position> positions_;
    Money realized_total_paise_ = 0;
};

}  // namespace arth