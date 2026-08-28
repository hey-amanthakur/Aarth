#pragma once

#include "arth/cost/cost_model.hpp"
#include "arth/order.hpp"
#include "arth/types.hpp"

#include <nlohmann/json.hpp>

#include <deque>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace arth {

using nlohmann::json;

// FIFO round-trip attribution and P&L accumulation.
//
// Owns the open-leg queue per symbol and, on each executed fill, matches it
// against the earliest open legs, prices the closed round trips (gross, cost
// share, tax provision, net), accumulates totals (gross/cost/tax) plus the
// per-day net series, and emits one JSON record per closed round trip.
//
// A single responsibility (round-trip accounting); the simulator coordinates,
// and a callback lets the risk engine observe realized net per round trip
// (dependency injection / DIP) without the ledger depending on RiskEngine.
class RoundTripLedger {
public:
    using RoundTripObserver = std::function<void(const Fill&, Money realized_net)>;

    explicit RoundTripLedger(double tax_rate = 0.0, RoundTripObserver observer = nullptr)
        : tax_rate_(tax_rate), observer_(std::move(observer)) {}

    // Register an executed fill (entry or exit) with the cost of that leg.
    // Closes open legs FIFO and appends a trade record per round trip.
    void record_fill(const Fill& fill, const CostBreakdown& fill_cost);

    // Accumulated totals.
    Money gross_pnl_paise() const { return gross_total_; }
    const CostBreakdown& costs() const { return cost_total_; }
    Money tax_provision_paise() const { return tax_total_; }
    Money net_pnl_paise() const {
        return gross_total_ - cost_total_.total_paise() - tax_total_;
    }

    // Per-day net realized (key = day index derived from timestamp).
    const std::map<int64_t, Money>& daily_net() const { return daily_net_; }
    const std::vector<json>& trades() const { return trades_; }
    size_t round_trips() const { return trades_.size(); }

private:
    struct Leg {
        int64_t qty;
        Money px;
        Side entry_side;
        CostBreakdown cost;
        int64_t ts;
        std::string strategy;
    };

    double tax_rate_;
    RoundTripObserver observer_;
    std::unordered_map<std::string, std::deque<Leg>> legs_;
    Money gross_total_ = 0;
    CostBreakdown cost_total_;
    Money tax_total_ = 0;
    std::map<int64_t, Money> daily_net_;
    std::vector<json> trades_;
};

}  // namespace arth
