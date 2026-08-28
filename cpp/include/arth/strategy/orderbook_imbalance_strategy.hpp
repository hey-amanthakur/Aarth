#pragma once

#include "arth/strategy/position_tracker.hpp"
#include "arth/strategy/strategy.hpp"

namespace arth {

// Order-book imbalance: trades the direction of liquidity pressure when the
// spread is tight and liquidity sufficient. The expected move must clear the
// cost gate or the trade is refused.
class OrderBookImbalanceStrategy : public IStrategy {
public:
    explicit OrderBookImbalanceStrategy(const StrategyConfig& cfg);

    void onMarketEvent(const MarketEvent& event, IExecution& exec) override;
    void onFill(const Fill& fill) override;
    void reset() override;
    const std::string& name() const override { return name_; }
    json stats() const override;

private:
    StrategyConfig cfg_;
    std::string name_;
    PositionTracker tracker_;
    int signals_ = 0;
};

}  // namespace arth