#pragma once

#include "arth/accounting/pnl.hpp"
#include "arth/accounting/portfolio.hpp"
#include "arth/execution/broker.hpp"
#include "arth/risk/risk_engine.hpp"
#include "arth/strategy/strategy.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace arth {

using nlohmann::json;

struct BacktestParams {
    std::string market_data_path;
    std::string strategy_config_path;
    std::string charges_path;        // charge config JSON (e.g. equity_intraday)
    std::string risk_config_path;    // optional risk limits JSON
    std::string output_dir = "data/backtests";
    std::string ledger_name = "session";

    Money initial_capital_paise = rupees(1'000'000);
    double tax_rate = 0.0;
    Money risk_buffer_paise = 0;

    int64_t latency_base_us = 1500;
    int64_t latency_jitter_us = 750;
    double latency_drop_probability = 0.001;
    double participation = 1.0;      // passive-fill queue participation (0..1)
    uint64_t seed = 42;

    bool flatten_at_end = true;
};

struct BacktestReport {
    int64_t period_start_us = 0;
    int64_t period_end_us = 0;

    Money gross_pnl_paise = 0;
    CostBreakdown costs;
    Money measured_slippage_paise = 0;
    Money net_pnl_paise = 0;
    Money tax_provision_paise = 0;
    Money net_after_tax_paise = 0;

    int orders_submitted = 0;
    int orders_filled = 0;
    int trades = 0;          // completed round trips
    int winners = 0;
    int losers = 0;
    double win_rate = 0.0;
    double profit_factor = 0.0;
    double sharpe = 0.0;
    double sortino = 0.0;
    double max_drawdown_pct = 0.0;
    double cagr_pct = 0.0;
    Money avg_trade_gross_paise = 0;
    Money avg_trade_costs_paise = 0;
    Money avg_trade_net_paise = 0;
    Money best_day_paise = 0;
    Money worst_day_paise = 0;
    int rejected_orders = 0;
    int kill_switch_tripped = 0;

    // Verdict: the platform's purpose is to reject strategies without a
    // statistically defensible net edge.
    std::string verdict;       // APPROVE | REJECT
    std::vector<std::string> verdict_reasons;

    json summary() const;
};

// Deterministic, replayable event-driven backtester for a single strategy.
class Simulator {
public:
    explicit Simulator(BacktestParams params);
    ~Simulator();

    BacktestReport run();

    // Raw records for persistence / dashboard.
    const std::vector<json>& fills_log() const;
    const std::vector<json>& orders_log() const;
    const std::vector<json>& trades_log() const;

private:
    struct Impl;
    mutable std::unique_ptr<Impl> impl_;
};

}  // namespace arth