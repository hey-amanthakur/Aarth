#pragma once

#include "arth/accounting/portfolio.hpp"
#include "arth/order.hpp"
#include "arth/types.hpp"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace arth {

struct RiskLimits {
    Money max_daily_loss_paise = 100'000;
    int max_total_positions = 20;
    int64_t max_position_per_symbol = 2000;
    int64_t max_order_size_shares = 5000;
    Money max_order_notional_paise = 5'000'000;
    Money max_symbol_exposure_paise = 1'000'000;
    double max_strategy_exposure_pct = 45.0;
    double max_symbol_exposure_pct = 30.0;
    int max_orders_per_second = 20;
    double max_drawdown_pct = 12.0;
    int64_t stale_data_timeout_ms = 1500;
    double max_tick_jump_pct = 8.0;
    double volatility_limit_pct = 12.0;
};

struct MarketStateSnapshot {
    std::map<std::string, Money> last_price_paise;
    std::map<std::string, Money> prev_price_paise;
    std::map<std::string, int64_t> last_ts_us;
};

// Feed-quality guard: watches a single market-data feed for stale data,
// absurd single-tick jumps, and breaches of the intraday volatility limit.
// Kept separate from order/portfolio risk so it is independently testable and
// so a change to feed semantics never touches order-level limits (SRP).
class IMarketGuard {
public:
    virtual ~IMarketGuard() = default;

    struct Verdict {
        bool approved = false;
        std::string reason;
    };

    virtual Verdict approve(const std::string& symbol, Money price_paise, int64_t ts_us,
                            const MarketStateSnapshot& market) const = 0;
};

class MarketGuard : public IMarketGuard {
public:
    explicit MarketGuard(RiskLimits limits) : limits_(limits) {}

    Verdict approve(const std::string& symbol, Money price_paise, int64_t ts_us,
                    const MarketStateSnapshot& market) const override;

private:
    RiskLimits limits_;
};

// Hard risk limits that can override the strategy. Independent kill switch.
// Depends on the IMarketGuard abstraction, not the concrete guard (DIP); a
// caller may inject a different feed-quality guard (e.g. a mock in tests).
class RiskEngine {
public:
    RiskEngine(RiskLimits limits, Money initial_capital)
        : limits_(limits), initial_capital_(initial_capital), peak_capital_(initial_capital),
          market_guard_(std::make_unique<MarketGuard>(limits)) {}

    RiskEngine(RiskLimits limits, Money initial_capital, std::unique_ptr<IMarketGuard> guard)
        : limits_(limits), initial_capital_(initial_capital), peak_capital_(initial_capital),
          market_guard_(std::move(guard)) {}

    struct Verdict {
        bool approved = false;
        std::string reason;
    };

    // order_notional_paise is the true notional of the order (quantity * price;
    // for MARKET orders the caller supplies quantity * mid). Passing it in
    // explicitly avoids the MARKET-order limit-price==0 notional bypass.
    // Uses IPortfolio so the engine depends on the accounting abstraction (DIP).
    // ts_us enables the orders-per-second limiter (0 disables the rate check).
    Verdict approve_new_order(const Order& order, const IPortfolio& portfolio,
                              const MarketStateSnapshot& market,
                              Money order_notional_paise,
                              double strategy_exposure_pct,
                              double symbol_exposure_pct,
                              int64_t ts_us = 0);
    Verdict approve_market(const std::string& symbol, Money price_paise, int64_t ts_us,
                           const MarketStateSnapshot& market) const;

    // Feedback loop.
    void on_fill(const Fill& fill, Money mtm_pnl_paise);

    // Kill switch.
    void set_kill(bool k) { killed_ = k; }
    bool killed() const { return killed_ || (kill_file_path_ && std::filesystem::exists(*kill_file_path_)); }
    void arm_kill_file(std::filesystem::path p) { kill_file_path_ = std::move(p); }

    Money realized_today_paise() const { return realized_today_paise_; }
    // Drawdown as a percentage (0..100), NOT a paise amount.
    double drawdown_pct() const { return peak_capital_ > 0 ? (peak_capital_ - equity_) * 100.0 / peak_capital_ : 0.0; }
    Money equity_paise() const { return equity_; }
    int rejected_count() const { return rejected_count_; }
    size_t orders_submitted() const { return orders_submitted_; }
    void track_submission() { ++orders_submitted_; }

private:
    RiskLimits limits_;
    Money initial_capital_;
    Money equity_ = initial_capital_;
    Money peak_capital_ = initial_capital_;
    Money realized_today_paise_ = 0;
    int rejected_count_ = 0;
    size_t orders_submitted_ = 0;
    bool killed_ = false;
    std::optional<std::filesystem::path> kill_file_path_;
    std::unique_ptr<IMarketGuard> market_guard_;
    std::deque<int64_t> submission_times_us_;
};

inline RiskLimits risk_limits_from_json(const nlohmann::json& j) {
    RiskLimits l;
    const auto& m = j.at("risk_engine").at("hard_limits");
    l.max_daily_loss_paise = m.value("max_daily_loss_paise", l.max_daily_loss_paise);
    l.max_total_positions = m.value("max_total_positions", l.max_total_positions);
    l.max_position_per_symbol = m.value("max_position_per_symbol", l.max_position_per_symbol);
    l.max_order_size_shares = m.value("max_order_size_shares", l.max_order_size_shares);
    l.max_order_notional_paise = m.value("max_order_notional_paise", l.max_order_notional_paise);
    l.max_symbol_exposure_paise = m.value("max_symbol_exposure_paise", l.max_symbol_exposure_paise);
    l.max_strategy_exposure_pct = m.value("max_strategy_exposure_pct", l.max_strategy_exposure_pct);
    l.max_symbol_exposure_pct = m.value("max_symbol_exposure_pct", l.max_symbol_exposure_pct);
    l.max_orders_per_second = m.value("max_orders_per_second", l.max_orders_per_second);
    l.max_drawdown_pct = m.value("max_drawdown_pct", l.max_drawdown_pct);
    const auto& g = j.at("risk_engine").at("market_guard");
    l.stale_data_timeout_ms = g.value("stale_data_timeout_ms", l.stale_data_timeout_ms);
    l.max_tick_jump_pct = g.value("max_tick_jump_pct", l.max_tick_jump_pct);
    l.volatility_limit_pct = g.value("volatility_limit_pct", l.volatility_limit_pct);
    return l;
}

}  // namespace arth