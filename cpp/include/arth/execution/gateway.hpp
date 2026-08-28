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
    //
    // Market-state bookkeeping used by the risk guards:
    //   last_ts_us   --- time of the baseline reference for feed-liveness
    //                    (set on the first observation; used to detect stale data)
    //   last_price   --- the current price
    //   prev_price   --- the previous observation (intraday-move baseline)
    void set_snapshot(const std::string& symbol, const OrderBookSnapshot& snap) {
        books_[symbol] = snap;
        // Roll the previous current price into the intraday-move baseline.
        auto it = mkt_state_.last_price_paise.find(symbol);
        if (it != mkt_state_.last_price_paise.end() && it->second != 0) {
            mkt_state_.prev_price_paise[symbol] = it->second;
        }
        mkt_state_.last_price_paise[symbol] = snap.mid();
        // Record the reference time once so a later feed gap can be detected.
        mkt_state_.last_ts_us.emplace(symbol, snap.timestamp_us);
    }

    void on_fill(const Fill& fill, Money realized_pnl_paise);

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