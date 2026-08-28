#pragma once

#include "arth/accounting/trade_gate.hpp"
#include "arth/execution/broker.hpp"
#include "arth/market/market_types.hpp"
#include "arth/risk/risk_engine.hpp"
#include "arth/strategy/strategy.hpp"

#include <map>
#include <string>

namespace arth {

// Single choke point between strategies and the market.
// Order flow: Strategy intent -> risk gates -> cost/edge gate -> OMS -> Broker.
class TradeGateway : public IExecution {
public:
    TradeGateway(RiskEngine& risk, Portfolio& portfolio, OrderManager& oms,
                 const TradeGate& gate, Money risk_buffer_paise, Money equity_basis_paise)
        : risk_(risk), portfolio_(portfolio), oms_(oms), gate_(gate),
          risk_buffer_paise_(risk_buffer_paise), equity_basis_paise_(equity_basis_paise) {}

    bool submit(Order order, Money projected_exit_paise) override;
    bool cancel(OrderId id) override;
    int64_t position(const std::string& symbol) const override;
    OrderBookSnapshot snapshot(const std::string& symbol) const override;
    Money mid(const std::string& symbol) const override;
    const std::string& last_rejection() const override { return last_reason_; }

    // Feed the gateway with live/current quotes so it can price gates.
    void set_snapshot(const std::string& symbol, const OrderBookSnapshot& snap) {
        books_[symbol] = snap;
        mkt_state_.last_ts_us[symbol] = snap.timestamp_us;
        mkt_state_.last_price_paise[symbol] = snap.mid();
        if (mkt_state_.prev_price_paise.find(symbol) == mkt_state_.prev_price_paise.end() ||
            mkt_state_.last_price_paise[symbol] != 0) {
            mkt_state_.prev_price_paise[symbol] = mkt_state_.last_price_paise[symbol];
        }
    }

    void on_fill(const Fill& fill);

    bool killed() const { return risk_.killed(); }
    void set_killed(bool k) { risk_.set_kill(k); }

private:
    RiskEngine& risk_;
    Portfolio& portfolio_;
    OrderManager& oms_;
    const TradeGate& gate_;
    Money risk_buffer_paise_;
    Money equity_basis_paise_;
    std::map<std::string, OrderBookSnapshot> books_;
    mutable MarketStateSnapshot mkt_state_;
    std::string last_reason_;
};

}  // namespace arth