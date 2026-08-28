#pragma once

#include "arth/execution/broker.hpp"
#include "arth/market/market_types.hpp"
#include "arth/order.hpp"
#include "arth/types.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace arth {

struct RestingOrder {
    OrderId id = 0;
    std::string symbol;
    Side side = Side::BUY;
    Money price_paise = 0;
    int64_t remaining = 0;
    int64_t placed_at_us = 0;
};

// Queue-lane model:
//  - Aggressive (marketable) orders take liquidity by walking visible depth.
//  - Passive limit orders capture trade prints that cross their price, scaled
//    by a participation factor (0..1) that models queue position behind others.
class MatchingEngine {
public:
    explicit MatchingEngine(double participation = 1.0) : participation_(participation) {}

    void reset();

    // Update book from a market event and try to fill resting orders on prints.
    // Emits fills via on_fill.
    void process_market_event(const MarketEvent& event, const FillCallback& on_fill);

    // Attempt to execute an order against the latest book at activation time.
    // Aggressive remainder is returned as a resting order; MARKET remainder is
    // capped to visible depth (partial fill).
    // Returns fills produced (filled through on_fill) and whether a remainder
    // was restocked via add_resting.
    void attempt_aggressive(const Order& order, const OrderBookSnapshot& book,
                            int64_t ts_us, const FillCallback& on_fill);

    void add_resting(const Order& order, int64_t ts_us);
    void remove_resting(OrderId id);
    bool cancel(const Order& order);

    size_t resting_count() const { return resting_.size(); }

    // Last print price observed (for MTM helpers elsewhere).
    std::optional<Money> last_price(const std::string& symbol) const {
        auto it = last_px_.find(symbol);
        return it == last_px_.end() ? std::nullopt : std::optional<Money>(it->second);
    }

    const std::map<OrderId, RestingOrder>& resting() const { return resting_; }

private:
    void try_fill_resting(const MarketEvent& event, const FillCallback& on_fill);

    double participation_;
    std::map<OrderId, RestingOrder> resting_;
    std::map<std::string, Money> last_px_;
    std::map<std::string, int64_t> last_ts_;
};

}  // namespace arth