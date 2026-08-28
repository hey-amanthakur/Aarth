#pragma once

#include "arth/types.hpp"

#include <nlohmann/json.hpp>

namespace arth {

using nlohmann::json;

struct Order {
    OrderId id = 0;
    std::string symbol;
    std::string strategy;
    Side side = Side::BUY;
    OrderType type = OrderType::LIMIT;
    int64_t quantity = 0;
    Money limit_price_paise = 0;        // 0 for MARKET orders
    Money expected_edge_paise = 0;      // estimated net edge at submission (cost-gate output)
    OrderStatus status = OrderStatus::PENDING;
    int64_t requested_at_us = 0;        // strategy decision time
    int64_t acknowledged_at_us = 0;     // broker receive time (includes latency)
    int64_t filled_quantity = 0;

    bool is_active() const {
        return status == OrderStatus::PENDING || status == OrderStatus::NEW ||
               status == OrderStatus::PARTIALLY_FILLED;
    }
};

struct Fill {
    OrderId order_id = 0;
    std::string symbol;
    std::string strategy;
    Side side = Side::BUY;
    int64_t quantity = 0;
    Money price_paise = 0;
    int64_t timestamp_us = 0;
    // Executed at market, costed by the accounting layer.
    Money gross_notional_paise = 0;   // quantity * price (turnover)
};

struct Trade {
    // A Trade is a single executed order leg (an entry or an exit).
    // CostModel::calculate() prices exactly this leg.
    OrderId order_id = 0;
    std::string symbol;
    std::string strategy;
    Side side = Side::BUY;
    int64_t quantity = 0;
    Money price_paise = 0;
    Money turnover_paise = 0;         // quantity * price
    int64_t timestamp_us = 0;
};

inline json to_json(const Order& o) {
    return {
        {"id", o.id},
        {"symbol", o.symbol},
        {"strategy", o.strategy},
        {"side", to_string(o.side)},
        {"type", to_string(o.type)},
        {"quantity", o.quantity},
        {"limit_price", to_rupees(o.limit_price_paise)},
        {"expected_edge", to_rupees(o.expected_edge_paise)},
        {"status", to_string(o.status)},
        {"requested_at", unix_to_iso8601(o.requested_at_us)},
        {"acknowledged_at", unix_to_iso8601(o.acknowledged_at_us)},
        {"filled_quantity", o.filled_quantity}
    };
}

inline json to_json(const Fill& f) {
    return {
        {"order_id", f.order_id},
        {"symbol", f.symbol},
        {"strategy", f.strategy},
        {"side", to_string(f.side)},
        {"quantity", f.quantity},
        {"price", to_rupees(f.price_paise)},
        {"timestamp", unix_to_iso8601(f.timestamp_us)},
        {"turnover", to_rupees(f.gross_notional_paise)}
    };
}

inline json to_json(const Trade& t) {
    return {
        {"order_id", t.order_id},
        {"symbol", t.symbol},
        {"strategy", t.strategy},
        {"side", to_string(t.side)},
        {"quantity", t.quantity},
        {"price", to_rupees(t.price_paise)},
        {"turnover", to_rupees(t.turnover_paise)},
        {"timestamp", unix_to_iso8601(t.timestamp_us)}
    };
}

}  // namespace arth