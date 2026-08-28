#pragma once

#include "arth/market/market_types.hpp"
#include "arth/risk/risk_engine.hpp"
#include "arth/types.hpp"

#include <map>
#include <optional>
#include <string>

namespace arth {

// Narrow interface to the live market-data feed. Execution components depend on
// this abstraction instead of owning bookkeeping maps directly (SRP + DIP): the
// feed owns quote state (books) and the market-state baselines used by risk
// guards, so the gateway can stay focused on order routing.
class IMarketData {
public:
    virtual ~IMarketData() = default;

    // Ingest a fresh snapshot for a symbol. This rolls the previous current
    // price into the intraday-move baseline and records a reference time used
    // to detect a stale feed.
    virtual void update(const std::string& symbol, const OrderBookSnapshot& snap) = 0;

    virtual bool has(const std::string& symbol) const = 0;
    virtual const OrderBookSnapshot& book(const std::string& symbol) const = 0;
    virtual std::optional<Money> mid(const std::string& symbol) const = 0;

    // Baselines used by the risk market guards.
    virtual const MarketStateSnapshot& market_state() const = 0;
};

// Concrete market-data feed owning quote books and market-state baselines.
class MarketDataFeed : public IMarketData {
public:
    MarketDataFeed() = default;

    void update(const std::string& symbol, const OrderBookSnapshot& snap) override;
    bool has(const std::string& symbol) const override;
    const OrderBookSnapshot& book(const std::string& symbol) const override;
    std::optional<Money> mid(const std::string& symbol) const override;
    const MarketStateSnapshot& market_state() const override { return mkt_state_; }

private:
    std::map<std::string, OrderBookSnapshot> books_;
    MarketStateSnapshot mkt_state_;
};

}  // namespace arth
