#include "arth/strategy/mean_reversion_strategy.hpp"

#include <algorithm>
#include <cmath>

namespace arth {

MeanReversionStrategy::MeanReversionStrategy(const StrategyConfig& cfg)
    : cfg_(cfg), name_(cfg.name.empty() ? "mean_reversion" : cfg.name) {}

MeanReversionStrategy::SymState& MeanReversionStrategy::state(const std::string& symbol) {
    return states_[symbol];
}

double MeanReversionStrategy::zscore(const SymState& s, Money mid) const {
    if (s.var <= 0.0L) return 0.0;
    const double sd = std::sqrt(static_cast<double>(s.var));
    return sd == 0 ? 0.0 : (static_cast<double>(mid) - static_cast<double>(s.mean)) / sd;
}

void MeanReversionStrategy::onMarketEvent(const MarketEvent& event, IExecution& exec) {
    const std::string& sym = event.snapshot.symbol;
    if (std::find(cfg_.symbols.begin(), cfg_.symbols.end(), sym) == cfg_.symbols.end()) return;
    if (!event.has_quote || !event.snapshot.valid()) return;

    const int window = cfg_.param<int>("window", 60);
    const double z_entry = cfg_.param<double>("z_entry", -2.0);
    const double z_exit = cfg_.param<double>("z_exit", 0.0);
    const double z_stop = cfg_.param<double>("z_stop", -4.0);
    const int64_t max_pos = cfg_.param<int64_t>("max_position", 400);
    const double min_div = cfg_.param<double>("divergence", 0.0025);
    const double expected_rev_bps = cfg_.param<double>("expected_reversion_bps", 6.0);

    SymState& st = state(sym);
    Money mid = event.snapshot.mid();
    st.mids.push_back(mid);
    if (static_cast<int>(st.mids.size()) > window) st.mids.pop_front();
    if (static_cast<int>(st.mids.size()) < window) return;

    long double sum = 0;
    for (auto m : st.mids) sum += static_cast<long double>(m);
    st.mean = sum / static_cast<long double>(st.mids.size());
    long double sq = 0;
    for (auto m : st.mids) sq += (static_cast<long double>(m) - st.mean) * (static_cast<long double>(m) - st.mean);
    st.var = sq / static_cast<long double>(st.mids.size());

    const double z = zscore(st, mid);

    if (st.position > 0) {
        if (z >= z_exit) {
            Order o;
            o.symbol = sym; o.strategy = name_; o.side = Side::SELL;
            o.type = OrderType::MARKET; o.quantity = st.position;
            o.requested_at_us = event.snapshot.timestamp_us;
            exec.submit(o, mid);
        } else if (z <= z_stop) {
            Order o;
            o.symbol = sym; o.strategy = name_; o.side = Side::SELL;
            o.type = OrderType::MARKET; o.quantity = st.position;
            o.requested_at_us = event.snapshot.timestamp_us;
            exec.submit(o, mid);
        }
        return;
    }

    if (z <= z_entry) {
        const double dev = std::fabs(static_cast<double>(mid) - static_cast<double>(st.mean)) /
                           static_cast<double>(st.mean);
        if (dev >= min_div) {
            Order o;
            o.symbol = sym; o.strategy = name_; o.side = Side::BUY;
            o.type = OrderType::LIMIT;
            o.quantity = std::min<int64_t>(max_pos, cfg_.param<int64_t>("order_qty", 100));
            o.limit_price_paise = event.snapshot.best_ask();
            o.requested_at_us = event.snapshot.timestamp_us;
            const Money proj_exit = mid +
                (mid * static_cast<Money>(expected_rev_bps * 100) / 10000);
            exec.submit(o, proj_exit);
        }
    }
}

void MeanReversionStrategy::onFill(const Fill& fill) {
    SymState& st = state(fill.symbol);
    if (fill.side == Side::BUY) {
        if (st.position == 0) st.entry = fill.price_paise;
        st.position += fill.quantity;
    } else {
        st.position -= fill.quantity;
        if (st.position <= 0) st.entry = 0;
    }
}

void MeanReversionStrategy::reset() {
    states_.clear();
}

json MeanReversionStrategy::stats() const {
    return {{"symbols", states_.size()}};
}

}  // namespace arth