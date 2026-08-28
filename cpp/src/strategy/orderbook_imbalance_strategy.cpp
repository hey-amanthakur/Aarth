#include "arth/strategy/orderbook_imbalance_strategy.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace arth {

OrderBookImbalanceStrategy::OrderBookImbalanceStrategy(const StrategyConfig& cfg)
    : cfg_(cfg), name_(cfg.name.empty() ? "orderbook_imbalance" : cfg.name) {}

void OrderBookImbalanceStrategy::onMarketEvent(const MarketEvent& event, IExecution& exec) {
    const std::string& sym = event.snapshot.symbol;
    if (std::find(cfg_.symbols.begin(), cfg_.symbols.end(), sym) == cfg_.symbols.end()) return;
    if (!event.has_quote || !event.snapshot.valid()) return;

    const double threshold = cfg_.param<double>("imbalance_threshold", 0.65);
    const double max_spread_bps = cfg_.param<double>("max_spread_bps", 3.0);
    const int64_t min_liq = cfg_.param<int64_t>("min_quote_liquidity", 100);
    const int64_t max_pos = cfg_.param<int64_t>("max_position", 300);
    const double min_edge_bps = cfg_.param<double>("min_edge_bps", 1.5);

    const double imb = event.snapshot.depth_imbalance();
    const double spread = event.snapshot.spread_bps();
    const Money mid = event.snapshot.mid();

    if (std::llabs(tracker_.quantity(sym)) >= max_pos) {
        // Halt new entries, but still allow the gate to manage exits later.
        return;
    }

    if (spread > max_spread_bps) return;

    Side entry_side;
    if (imb >= threshold && event.snapshot.bid_levels[0].quantity >= min_liq) {
        entry_side = Side::BUY;
    } else if (imb <= -threshold && event.snapshot.ask_levels[0].quantity >= min_liq) {
        entry_side = Side::SELL;
    } else {
        return;
    }

    Order o;
    o.symbol = sym;
    o.strategy = name_;
    o.side = entry_side;
    o.type = OrderType::MARKET;
    o.quantity = std::min<int64_t>(max_pos, cfg_.param<int64_t>("order_qty", 100));
    o.requested_at_us = event.snapshot.timestamp_us;
    // Projected exit: the minimum move that must clear costs, or nothing trades.
    const Money proj_exit =
        mid + static_cast<Money>((entry_side == Side::BUY ? 1 : -1) *
                                 std::llround(mid * (min_edge_bps + 2.0) / 10000.0));
    if (exec.submit(o, proj_exit)) ++signals_;
}

void OrderBookImbalanceStrategy::onFill(const Fill& fill) {
    tracker_.on_fill(fill);
}

void OrderBookImbalanceStrategy::reset() {
    tracker_.reset();
    signals_ = 0;
}

json OrderBookImbalanceStrategy::stats() const {
    return {{"signals", signals_}};
}

namespace {
struct Registrar {
    Registrar() {
        StrategyRegistry::instance().register_class(
            "OrderBookImbalanceStrategy",
            [](const StrategyConfig& cfg) -> std::unique_ptr<IStrategy> {
                return std::make_unique<OrderBookImbalanceStrategy>(cfg);
            });
    }
} registrar;
}  // namespace

}  // namespace arth