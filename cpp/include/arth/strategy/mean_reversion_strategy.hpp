#pragma once

#include "arth/strategy/position_tracker.hpp"
#include "arth/strategy/strategy.hpp"

#include <deque>
#include <unordered_map>

namespace arth {

// Z-score mean reversion on rolling mid prices. Enter when z is far below zero,
// exit when it reverts toward zero (or hits the stop band).
class MeanReversionStrategy : public IStrategy {
public:
    explicit MeanReversionStrategy(const StrategyConfig& cfg);

    void onMarketEvent(const MarketEvent& event, IExecution& exec) override;
    void onFill(const Fill& fill) override;
    void reset() override;
    const std::string& name() const override { return name_; }
    json stats() const override;

private:
    struct SymState {
        std::deque<Money> mids;
        long double mean = 0.0L;
        long double var = 0.0L;
    };
    double zscore(const SymState& s, Money mid) const;
    SymState& state(const std::string& symbol);

    StrategyConfig cfg_;
    std::string name_;
    std::unordered_map<std::string, SymState> states_;
    PositionTracker tracker_;
};

}  // namespace arth