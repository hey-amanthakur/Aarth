#pragma once

#include "arth/market/market_types.hpp"
#include "arth/order.hpp"
#include "arth/types.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace arth {

using nlohmann::json;

// What a strategy may do with the market. Implemented by TradeGateway.
class IExecution {
public:
    virtual ~IExecution() = default;

    // Submit an order with the strategy's projected exit (mid-based).
    // Returns true if the gateway accepted it (gate + risk approved) / false + reason.
    virtual bool submit(Order order, Money projected_exit_paise) = 0;
    virtual bool cancel(OrderId id) = 0;
    virtual int64_t position(const std::string& symbol) const = 0;
    virtual OrderBookSnapshot snapshot(const std::string& symbol) const = 0;
    virtual Money mid(const std::string& symbol) const = 0;
    virtual const std::string& last_rejection() const = 0;
};

struct StrategyConfig {
    std::string name;
    std::string clazz;
    std::string instrument_class;
    std::vector<std::string> symbols;
    Money initial_capital_paise = 0;
    json params = json::object();
    Money risk_buffer_paise = rupees(1.0);

    static StrategyConfig from_json(const json& j) {
        StrategyConfig c;
        const auto& s = j.at("strategy");
        c.name = s.value("name", "");
        c.clazz = s.value("class", "");
        c.instrument_class = s.value("instrument_class", "EQUITY_INTRADAY");
        if (s.contains("symbols")) {
            for (const auto& sym : s.at("symbols")) c.symbols.push_back(sym.get<std::string>());
        }
        c.params = s.value("params", json::object());
        // Optional per-strategy risk buffer (in paise) that the edge-cost gate
        // must clear on top of the platform-wide default.
        if (c.params.is_object() && c.params.contains("risk_buffer_paise")) {
            c.risk_buffer_paise = c.params.at("risk_buffer_paise").get<Money>();
        }
        return c;
    }

    template <typename T>
    T param(const std::string& key, T fallback) const {
        if (params.contains(key)) return params.at(key).get<T>();
        return fallback;
    }
};

class IStrategy {
public:
    virtual ~IStrategy() = default;

    virtual void onMarketEvent(const MarketEvent& event, IExecution& exec) = 0;
    virtual void onFill(const Fill& fill) = 0;
    virtual void reset() = 0;
    virtual const std::string& name() const = 0;
    virtual json stats() const = 0;
};

// Factory + registry so strategies are discovered by class name from config.
// Concrete strategies self-register at static-init time, so extending the
// platform with a new strategy never requires editing this central header
// (OCP). The registry owns the class-name -> constructor mapping.
class StrategyRegistry {
public:
    using Factory = std::unique_ptr<IStrategy> (*)(const StrategyConfig&);

    static StrategyRegistry& instance();
    StrategyRegistry(const StrategyRegistry&) = delete;
    StrategyRegistry& operator=(const StrategyRegistry&) = delete;

    void register_class(const std::string& clazz, Factory factory);
    std::unique_ptr<IStrategy> create(const StrategyConfig& cfg) const;

private:
    StrategyRegistry() = default;
    std::unordered_map<std::string, Factory> makers_;
};

// Convenience for call sites that build one strategy from a config.
std::unique_ptr<IStrategy> make_strategy(const StrategyConfig& cfg);

}  // namespace arth