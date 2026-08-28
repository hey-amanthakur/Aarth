#include "arth/backtest/matching_engine.hpp"

#include <cmath>
#include <deque>

namespace arth {

void MatchingEngine::reset() {
    resting_.clear();
    last_px_.clear();
    last_ts_.clear();
}

void MatchingEngine::process_market_event(const MarketEvent& event, const FillCallback& on_fill) {
    const auto& snap = event.snapshot;
    last_px_[snap.symbol] = snap.mid();
    last_ts_[snap.symbol] = snap.timestamp_us;
    if (event.has_print) {
        // A trade print changes the "last" and creates aggressor flow that can
        // trade against our passive orders.
        last_px_[snap.symbol] = event.print.price_paise;
        try_fill_resting(event, on_fill);
    }
}

void MatchingEngine::try_fill_resting(const MarketEvent& event, const FillCallback& on_fill) {
    const std::string& sym = event.snapshot.symbol;
    const Money print_px = event.print.price_paise;
    const int64_t print_qty = event.print.quantity;

    std::vector<OrderId> done;
    for (auto& [id, r] : resting_) {
        if (r.symbol != sym || r.remaining <= 0) continue;

        bool fillable = false;
        if (r.side == Side::BUY) {
            fillable = print_px <= r.price_paise;  // a seller aggressed down to our bid
        } else {
            fillable = print_px >= r.price_paise;  // a buyer aggressed up to our ask
        }
        if (!fillable) continue;

        int64_t take = static_cast<int64_t>(std::llround(print_qty * participation_));
        // Participation too low to take any shares -> no fill (never fabricate
        // a 1-share fill just because the factor truncated to zero).
        if (take <= 0) continue;
        take = std::min<int64_t>(take, r.remaining);
        r.remaining -= take;

        Fill f;
        f.order_id = id;
        f.symbol = sym;
        f.strategy = "";  // filled by caller (OMS lookup)
        f.side = r.side;
        f.quantity = take;
        f.price_paise = r.price_paise;
        f.timestamp_us = event.snapshot.timestamp_us;
        f.gross_notional_paise = mul_money(take, r.price_paise);
        if (on_fill) on_fill(f);

        if (r.remaining <= 0) done.push_back(id);
    }
    for (OrderId id : done) resting_.erase(id);
}

void MatchingEngine::attempt_aggressive(const Order& order, const OrderBookSnapshot& book,
                                        int64_t ts_us, const FillCallback& on_fill) {
    if (order.quantity <= 0) return;

    bool marketable = false;
    switch (order.type) {
        case OrderType::MARKET:
            marketable = book.valid();
            break;
        case OrderType::LIMIT:
        case OrderType::IOC:
            if (!book.valid()) return;
            marketable = (order.side == Side::BUY && order.limit_price_paise >= book.best_ask()) ||
                         (order.side == Side::SELL && order.limit_price_paise <= book.best_bid());
            break;
    }

    if (marketable) {
        int64_t need = order.quantity;
        const auto& levels = (order.side == Side::BUY) ? book.ask_levels : book.bid_levels;
        for (const auto& lvl : levels) {
            if (need <= 0 || lvl.quantity <= 0) break;
            Money px = lvl.price_paise;
            if (order.type != OrderType::MARKET) {
                px = order.side == Side::BUY ? std::min(px, order.limit_price_paise)
                                             : std::max(px, order.limit_price_paise);
            }
            if (px <= 0) break;
            int64_t take = std::min<int64_t>(need, lvl.quantity);
            Fill f;
            f.order_id = order.id;
            f.symbol = order.symbol;
            f.side = order.side;
            f.quantity = take;
            f.price_paise = px;
            f.timestamp_us = ts_us;
            f.gross_notional_paise = mul_money(take, px);
            if (on_fill) on_fill(f);
            need -= take;
        }
        // Remainder beyond visible depth is not filled (partial fill).
        if (need > 0 && order.type == OrderType::LIMIT && order.side == Side::BUY &&
            order.limit_price_paise >= book.best_ask()) {
            // Leave a resting order at the limit for later prints.
            RestingOrder r{order.id, order.symbol, order.side, order.limit_price_paise, need, ts_us};
            resting_[order.id] = r;
        } else if (need > 0 && order.type == OrderType::LIMIT && order.side == Side::SELL &&
                   order.limit_price_paise <= book.best_bid()) {
            RestingOrder r{order.id, order.symbol, order.side, order.limit_price_paise, need, ts_us};
            resting_[order.id] = r;
        }
        return;
    }

    if (order.type == OrderType::LIMIT) {
        // Passive limit: rest in the book until a print crosses it.
        RestingOrder r{order.id, order.symbol, order.side, order.limit_price_paise,
                       order.quantity, ts_us};
        resting_[order.id] = r;
    }
    // IOC that is not marketable simply dies.
}

void MatchingEngine::add_resting(const Order& order, int64_t ts_us) {
    RestingOrder r{order.id, order.symbol, order.side, order.limit_price_paise,
                   order.quantity, ts_us};
    resting_[order.id] = r;
}

bool MatchingEngine::cancel(const Order& order) {
    auto it = resting_.find(order.id);
    if (it == resting_.end()) return false;
    resting_.erase(it);
    return true;
}

void MatchingEngine::remove_resting(OrderId id) { resting_.erase(id); }

}  // namespace arth