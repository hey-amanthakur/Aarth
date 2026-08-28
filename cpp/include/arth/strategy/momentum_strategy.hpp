#pragma once

#include "arth/strategy/position_tracker.hpp"
#include "arth/strategy/strategy.hpp"

#include <deque>
#include <unordered_map>

namespace arth {

// Long-only trend-following: buys when the share of up-moves over the
// lookback exceeds a threshold and exits when the trend fades or the stop hits.
// The trade gate decides whether the expected edge actually clears costs.
class MomentumStrategy : public IStrategy {
public:
    explicit MomentumStrategy(const StrategyConfig& cfg);

    void onMarketEvent(const MarketEvent& event, IExecution& exec) override;
    void onFill(const Fill& fill) override;
    void reset() override;
    const std::string& name() const override { return name_; }
    json stats() const override;

private:
    struct SymState {
        std::deque<Money> mids;
    };
    double fraction_up(const SymState& s) const;
    SymState& state(const std::string& symbol);

    StrategyConfig cfg_;
    std::string name_;
    std::unordered_map<std::string, SymState> states_;
    PositionTracker tracker_;
    int signals_ = 0;
    int exits_ = 0;
};

}  // namespace arth