#pragma once

#include "arth/order.hpp"

#include <string>
#include <unordered_map>

namespace arth {

// Per-symbol position accounting shared by strategies (DRY/LSP). Keeps a signed
// position and the reference entry price of the fill that opened it (cleared
// again when the book reaches or crosses flat), mirroring the semantics the
// momentum and mean-reversion strategies originally implemented in parallel.
class PositionTracker {
public:
    void on_fill(const Fill& fill);
    int64_t quantity(const std::string& symbol) const;
    Money entry(const std::string& symbol) const;
    void reset();

private:
    std::unordered_map<std::string, int64_t> pos_;
    std::unordered_map<std::string, Money> entry_;
};

inline void PositionTracker::on_fill(const Fill& fill) {
    int64_t& p = pos_[fill.symbol];
    if (fill.side == Side::BUY) {
        if (p == 0) entry_[fill.symbol] = fill.price_paise;
        p += fill.quantity;
    } else {
        p -= fill.quantity;
        if (p <= 0) entry_[fill.symbol] = 0;
    }
}

inline int64_t PositionTracker::quantity(const std::string& symbol) const {
    auto it = pos_.find(symbol);
    return it == pos_.end() ? 0 : it->second;
}

inline Money PositionTracker::entry(const std::string& symbol) const {
    auto it = entry_.find(symbol);
    return it == entry_.end() ? 0 : it->second;
}

inline void PositionTracker::reset() {
    pos_.clear();
    entry_.clear();
}

}  // namespace arth