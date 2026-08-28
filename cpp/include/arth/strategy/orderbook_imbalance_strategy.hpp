#pragma once

#include "arth/strategy/strategy.hpp"

#include <unordered_map>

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
    std::unordered_map<std::string, int64_t> positions_;
    StrategyConfig cfg_;
    std::string name_;
    int signals_ = 0;
};

}  // namespace arth