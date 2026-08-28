#include "arth/strategy/momentum_strategy.hpp"

#include <algorithm>
#include <cmath>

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
    const double entry_th = cfg_.param<double>("entry_threshold", 0.73);
    const double exit_th = cfg_.param<double>("exit_threshold", 0.31);
    const int64_t max_pos = cfg_.param<int64_t>("max_position", 500);
    const double stop_pct = cfg_.param<double>("stop_loss", 0.15);
    const double expected_exit_bps = cfg_.param<double>("expected_exit_bps", 4.0);

    SymState& st = state(sym);
    Money mid = event.snapshot.mid();
    st.mids.push_back(mid);
    if (static_cast<int>(st.mids.size()) > lookback) st.mids.pop_front();

    if (st.mids.size() < static_cast<size_t>(std::max(lookback, 10))) return;

    const double frac = fraction_up(st);

    if (st.position > 0) {
        const double loss = (static_cast<long double>(mid) - st.entry) /
                            static_cast<long double>(st.entry);
        if (frac <= exit_th || loss <= -stop_pct) {
            Order o;
            o.symbol = sym;
            o.strategy = name_;
            o.side = Side::SELL;
            o.type = OrderType::MARKET;
            o.quantity = st.position;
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
    SymState& st = state(fill.symbol);
    if (fill.side == Side::BUY) {
        if (st.position == 0) st.entry = fill.price_paise;
        st.position += fill.quantity;
    } else {
        st.position -= fill.quantity;
        if (st.position <= 0) st.entry = 0;
    }
}

void MomentumStrategy::reset() {
    states_.clear();
    signals_ = 0;
    exits_ = 0;
}

json MomentumStrategy::stats() const {
    return {{"signals", signals_}, {"exits", exits_}};
}

}  // namespace arth