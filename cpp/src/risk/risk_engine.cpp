#include "arth/risk/risk_engine.hpp"

#include <cmath>

namespace arth {

RiskEngine::Verdict RiskEngine::approve_new_order(
    const Order& order, const IPortfolio& portfolio, const MarketStateSnapshot& /*market*/,
    Money order_notional_paise, double strategy_exposure_pct,
    double symbol_exposure_pct, int64_t ts_us) {
    if (killed()) return {false, "KILL SWITCH TRIPPED"};
    if (order.quantity <= 0) return {false, "non-positive quantity"};
    if (order.quantity > limits_.max_order_size_shares) {
        return {false, "order size exceeds max_order_size"};
    }
    if (limits_.max_daily_loss_paise > 0 && realized_today_paise_ <= -limits_.max_daily_loss_paise) {
        return {false, "max_daily_loss reached"};
    }
    if (limits_.max_drawdown_pct > 0 && drawdown_pct() >= limits_.max_drawdown_pct) {
        return {false, "max_drawdown reached"};
    }
    if (static_cast<int>(portfolio.open_symbols()) >= limits_.max_total_positions &&
        (portfolio.position(order.symbol) == nullptr ||
         portfolio.position(order.symbol)->quantity == 0)) {
        return {false, "max_total_positions reached"};
    }
    const Position* pos = portfolio.position(order.symbol);
    const int64_t new_pos = (pos ? pos->quantity : 0) + (order.side == Side::BUY ? order.quantity : -order.quantity);
    if (std::llabs(new_pos) > limits_.max_position_per_symbol) {
        return {false, "symbol position limit exceeded"};
    }
    // Symbol exposure in absolute paise: existing position + this order.
    if (limits_.max_symbol_exposure_paise > 0) {
        const Money current = pos ? mul_money(std::llabs(pos->quantity), pos->avg_price_paise) : 0;
        if (order_notional_paise > 0 && order_notional_paise + current > limits_.max_symbol_exposure_paise) {
            return {false, "symbol exposure (paise) exceeds max_symbol_exposure"};
        }
    }
    const Money notional = order_notional_paise;
    if (limits_.max_order_notional_paise > 0 && notional > limits_.max_order_notional_paise) {
        return {false, "order notional exceeds max_order_notional"};
    }
    if (symbol_exposure_pct > limits_.max_symbol_exposure_pct) {
        return {false, "symbol exposure limit exceeded"};
    }
    if (strategy_exposure_pct > limits_.max_strategy_exposure_pct) {
        return {false, "strategy exposure limit exceeded"};
    }
    // Orders-per-second throttling: sliding one-second window.
    if (limits_.max_orders_per_second > 0 && ts_us > 0) {
        const int64_t window_us = 1'000'000;
        while (!submission_times_us_.empty() &&
               ts_us - submission_times_us_.front() > window_us) {
            submission_times_us_.pop_front();
        }
        if (static_cast<int>(submission_times_us_.size()) >= limits_.max_orders_per_second) {
            return {false, "orders per second limit exceeded"};
        }
        submission_times_us_.push_back(ts_us);
    }
    return {true, "approved"};
}

RiskEngine::Verdict RiskEngine::approve_market(const std::string& symbol, Money price_paise,
                                               int64_t ts_us,
                                               const MarketStateSnapshot& market) const {
    auto v = market_guard_->approve(symbol, price_paise, ts_us, market);
    return {v.approved, v.reason};
}

IMarketGuard::Verdict MarketGuard::approve(const std::string& symbol, Money price_paise,
                                           int64_t ts_us,
                                           const MarketStateSnapshot& market) const {
    // Feed liveness: no quote observed for this symbol within the timeout.
    auto lit = market.last_ts_us.find(symbol);
    if (lit != market.last_ts_us.end() && limits_.stale_data_timeout_ms > 0 &&
        ts_us - lit->second > limits_.stale_data_timeout_ms * 1000) {
        return {false, "stale market data"};
    }
    // Absurd tick jump: current price vs the previous quote.
    auto last = market.last_price_paise.find(symbol);
    if (last != market.last_price_paise.end() && last->second > 0) {
        const double jump = std::fabs(price_paise - last->second) * 100.0 / last->second;
        if (jump > limits_.max_tick_jump_pct) return {false, "absurd tick jump"};
    }
    // Intraday volatility: current price vs the intraday-move baseline.
    auto open = market.prev_price_paise.find(symbol);
    if (open != market.prev_price_paise.end() && open->second > 0) {
        const double day_move = std::fabs(price_paise - open->second) * 100.0 / open->second;
        if (day_move > limits_.volatility_limit_pct) return {false, "max intraday volatility"};
    }
    return {true, "ok"};
}

void RiskEngine::on_fill(const Fill& /*fill*/, Money mtm_pnl_paise) {
    realized_today_paise_ += mtm_pnl_paise;
    equity_ = initial_capital_ + realized_today_paise_;
    if (equity_ > peak_capital_) peak_capital_ = equity_;
}

}  // namespace arth