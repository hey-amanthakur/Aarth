#include "arth/strategy/momentum_strategy.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace arth {

MomentumStrategy::MomentumStrategy(const StrategyConfig& cfg)
    : cfg_(cfg), name_(cfg.name.empty() ? "momentum" : cfg.name) {}

MomentumStrategy::SymState& MomentumStrategy::state(const std::string& symbol) {
    return states_[symbol];
}

double MomentumStrategy::fraction_up(const SymState& s) const {
    if (s.mids.size() < 2) return 0.0;
    int up = 0, total = 0;
    for (size_t i = 1; i < s.mids.size(); ++i) {
        if (s.mids[i] != s.mids[i - 1]) {
            ++total;
            if (s.mids[i] > s.mids[i - 1]) ++up;
        }
    }
    return total == 0 ? 0.0 : static_cast<double>(up) / total;
}

void MomentumStrategy::onMarketEvent(const MarketEvent& event, IExecution& exec) {
    const std::string& sym = event.snapshot.symbol;
    if (std::find(cfg_.symbols.begin(), cfg_.symbols.end(), sym) == cfg_.symbols.end()) return;
    if (!event.has_quote || !event.snapshot.valid()) return;

    const int lookback = cfg_.param<int>("lookback", 40);
    if (lookback < 2) return;  // fraction_up needs at least two prices
    const double entry_th = cfg_.param<double>("entry_threshold", 0.73);
    const double exit_th = cfg_.param<double>("exit_threshold", 0.31);
    const int64_t max_pos = cfg_.param<int64_t>("max_position", 500);
    const double stop_pct = cfg_.param<double>("stop_loss", 0.15);
    const double expected_exit_bps = cfg_.param<double>("expected_exit_bps", 4.0);

    SymState& st = state(sym);
    Money mid = event.snapshot.mid();
    st.mids.push_back(mid);
    if (static_cast<int>(st.mids.size()) > lookback) st.mids.pop_front();

    if (st.mids.size() < static_cast<size_t>(lookback)) return;

    const double frac = fraction_up(st);

    if (tracker_.quantity(sym) > 0) {
        const Money entry = tracker_.entry(sym);
        const double loss = entry > 0
            ? (static_cast<long double>(mid) - entry) / static_cast<long double>(entry)
            : 0.0;
        if (frac <= exit_th || loss <= -stop_pct) {
            Order o;
            o.symbol = sym;
            o.strategy = name_;
            o.side = Side::SELL;
            o.type = OrderType::MARKET;
            o.quantity = tracker_.quantity(sym);
            o.requested_at_us = event.snapshot.timestamp_us;
            exec.submit(o, mid);
            ++exits_;
        }
        return;
    }

    if (frac >= entry_th) {
        Order o;
        o.symbol = sym;
        o.strategy = name_;
        o.side = Side::BUY;
        o.type = OrderType::LIMIT;
        o.quantity = std::min<int64_t>(max_pos, cfg_.param<int64_t>("order_qty", 100));
        o.limit_price_paise = event.snapshot.best_ask();
        o.requested_at_us = event.snapshot.timestamp_us;
        const Money proj_exit = mid + (mid * static_cast<Money>(expected_exit_bps * 100) / 10000);
        if (exec.submit(o, proj_exit)) ++signals_;
    }
}

void MomentumStrategy::onFill(const Fill& fill) {
    tracker_.on_fill(fill);
}

void MomentumStrategy::reset() {
    states_.clear();
    tracker_.reset();
    signals_ = 0;
    exits_ = 0;
}

json MomentumStrategy::stats() const {
    return {{"signals", signals_}, {"exits", exits_}};
}

namespace {
// Self-register with the strategy registry (OCP: adding strategies never
// requires touching the central class-name switch).
struct Registrar {
    Registrar() {
        StrategyRegistry::instance().register_class(
            "MomentumStrategy",
            [](const StrategyConfig& cfg) -> std::unique_ptr<IStrategy> {
                return std::make_unique<MomentumStrategy>(cfg);
            });
    }
} registrar;
}  // namespace

}  // namespace arth