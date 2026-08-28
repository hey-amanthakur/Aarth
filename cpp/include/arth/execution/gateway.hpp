#pragma once

#include "arth/accounting/portfolio.hpp"
#include "arth/accounting/trade_gate.hpp"
#include "arth/execution/broker.hpp"
#include "arth/market/market_data_feed.hpp"
#include "arth/market/market_types.hpp"
#include "arth/risk/risk_engine.hpp"
#include "arth/strategy/strategy.hpp"

#include <string>

namespace arth {

// Single choke point between strategies and the market.
// Order flow: Strategy intent -> risk gates -> cost/edge gate -> OMS -> Broker.
// Depends on narrow abstractions (IMarketData, IPortfolio, ...) so the
// accounting/risk/market implementations can be swapped without touching
// execution (DIP). Quote bookkeeping lives in the injected feed (SRP).
class TradeGateway : public IExecution {
public:
    TradeGateway(RiskEngine& risk, IPortfolio& portfolio, OrderManager& oms,
                 IMarketData& market, const TradeGate& gate,
                 Money risk_buffer_paise, Money equity_basis_paise)
        : risk_(risk), portfolio_(portfolio), oms_(oms), market_(market),
          gate_(gate), risk_buffer_paise_(risk_buffer_paise),
          equity_basis_paise_(equity_basis_paise) {}

    bool submit(Order order, Money projected_exit_paise) override;
    bool cancel(OrderId id) override;
    int64_t position(const std::string& symbol) const override;
    OrderBookSnapshot snapshot(const std::string& symbol) const override;
    Money mid(const std::string& symbol) const override;
    const std::string& last_rejection() const override { return last_reason_; }

    bool killed() const { return risk_.killed(); }
    void set_killed(bool k) { risk_.set_kill(k); }

private:
    RiskEngine& risk_;
    IPortfolio& portfolio_;
    OrderManager& oms_;
    IMarketData& market_;
    const TradeGate& gate_;
    Money risk_buffer_paise_;
    Money equity_basis_paise_;
    std::string last_reason_;
};

}  // namespace arth