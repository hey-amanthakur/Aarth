#pragma once

#include "arth/types.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace arth {

// Top-of-book / single-level quote. Depth is expressed in levels.
static constexpr int kNumDepthLevels = 5;

struct DepthLevel {
    Money price_paise = 0;
    int64_t quantity = 0;
};

struct OrderBookSnapshot {
    int64_t timestamp_us = 0;
    std::string symbol;
    // bid_levels[0] is the best bid, ask_levels[0] is the best ask.
    std::array<DepthLevel, kNumDepthLevels> bid_levels{};
    std::array<DepthLevel, kNumDepthLevels> ask_levels{};
    int64_t last_trade_price_paise = 0;
    int64_t last_trade_quantity = 0;

    Money best_bid() const { return bid_levels[0].price_paise; }
    Money best_ask() const { return ask_levels[0].price_paise; }
    Money mid() const { return (best_bid() + best_ask()) / 2; }
    int64_t spread_paise() const { return best_ask() - best_bid(); }
    double spread_bps() const {
        Money m = mid();
        return m > 0 ? (spread_paise() * 10000.0) / static_cast<double>(m) : 0.0;
    }
    // Order-book imbalance in [-1, +1].
    double imbalance() const {
        double bid_q = static_cast<double>(bid_levels[0].quantity);
        double ask_q = static_cast<double>(ask_levels[0].quantity);
        double total = bid_q + ask_q;
        return total <= 0.0 ? 0.0 : (bid_q - ask_q) / total;
    }
    // Volume-weighted book imbalance across the full depth.
    double depth_imbalance() const {
        double bq = 0.0, aq = 0.0;
        for (const auto& l : bid_levels) bq += static_cast<double>(l.quantity);
        for (const auto& l : ask_levels) aq += static_cast<double>(l.quantity);
        double total = bq + aq;
        return total <= 0.0 ? 0.0 : (bq - aq) / total;
    }
    Money microprice() const {
        // Weight mid by book liquidity.
        double bid_q = static_cast<double>(bid_levels[0].quantity);
        double ask_q = static_cast<double>(ask_levels[0].quantity);
        double total = bid_q + ask_q;
        if (total <= 0.0) return mid();
        Money m = mid();
        Money half = (best_ask() - best_bid()) / 2;
        return m + static_cast<Money>((ask_q / total - bid_q / total) * static_cast<double>(half));
    }
    bool valid() const {
        return best_bid() > 0 && best_ask() > 0 && best_ask() > best_bid() &&
               bid_levels[0].quantity > 0 && ask_levels[0].quantity > 0;
    }
};

struct TradePrint {
    Money price_paise = 0;
    int64_t quantity = 0;
    int64_t timestamp_us = 0;
};

// A single market event: either a quote refresh (with book snapshot) and/or a trade print.
struct MarketEvent {
    OrderBookSnapshot snapshot;
    bool has_print = false;
    TradePrint print;
    bool has_quote = false;

    static MarketEvent quote_event(OrderBookSnapshot s) {
        MarketEvent e;
        e.snapshot = std::move(s);
        e.has_quote = true;
        return e;
    }
    static MarketEvent print_event(OrderBookSnapshot s, TradePrint p) {
        MarketEvent e;
        e.snapshot = std::move(s);
        e.print = p;
        e.has_print = true;
        e.has_quote = true;
        return e;
    }
};

}  // namespace arth