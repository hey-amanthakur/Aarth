#include "arth/execution/gateway.hpp"

#include <cmath>

namespace arth {

bool TradeGateway::submit(Order order, Money projected_exit_paise) {
    last_reason_.clear();
    if (killed()) {
        last_reason_ = "KILL SWITCH";
        return false;
    }

    auto bit = books_.find(order.symbol);
    if (bit == books_.end() || !bit->second.valid()) {
        last_reason_ = "no valid quote for gate";
        return false;
    }
    const OrderBookSnapshot& book = bit->second;

    // Market guard.
    auto mv = risk_.approve_market(order.symbol, book.mid(), book.timestamp_us, mkt_state_);
    if (!mv.approved) {
        last_reason_ = mv.reason;
        return false;
    }

    // Pre-trade risk validation.
    const Position* pos = portfolio_.position(order.symbol);
    const Money order_notional = mul_money(order.quantity,
        order.limit_price_paise > 0 ? order.limit_price_paise : book.mid());
    const Money exposure = order_notional +
        (pos ? mul_money(std::llabs(pos->quantity), pos->avg_price_paise) : 0);
    const Money strategy_exposure =
        std::llabs(portfolio_.total_open_notional_paise()) + order_notional;
    const double strategy_pct = equity_basis_paise_ > 0
        ? strategy_exposure * 100.0 / equity_basis_paise_ : 0.0;
    const double symbol_pct =
        equity_basis_paise_ > 0 ? exposure * 100.0 / equity_basis_paise_ : 0.0;

    auto rv = risk_.approve_new_order(order, portfolio_, mkt_state_, order_notional,
                                      strategy_pct, symbol_pct);
    if (!rv.approved) {
        last_reason_ = rv.reason;
        return false;
    }

    // Cost / expected-edge gate. This is the platform's centrepiece.
    TradeProposal prop;
    prop.symbol = order.symbol;
    prop.strategy = order.strategy;
    prop.side = order.side;
    prop.quantity = order.quantity;
    prop.entry_projection_paise = book.mid();
    prop.exit_projection_paise = projected_exit_paise > 0 ? projected_exit_paise : book.mid();
    prop.timestamp_us = order.requested_at_us;

    TradeDecision d = gate_.evaluate(prop, book, risk_buffer_paise_);
    if (!d.approved) {
        last_reason_ = d.reason;
        return false;
    }

    order.expected_edge_paise = d.expected_net_paise;
    oms_.submit(order, nullptr);
    return true;
}

bool TradeGateway::cancel(OrderId id) { return oms_.cancel(id); }

int64_t TradeGateway::position(const std::string& symbol) const {
    const Position* p = portfolio_.position(symbol);
    return p ? p->quantity : 0;
}

OrderBookSnapshot TradeGateway::snapshot(const std::string& symbol) const {
    auto it = books_.find(symbol);
    return it == books_.end() ? OrderBookSnapshot{} : it->second;
}

Money TradeGateway::mid(const std::string& symbol) const {
    auto it = books_.find(symbol);
    return it == books_.end() ? 0 : it->second.mid();
}

// Hook for the execution layer to report realized/MTM P&L back into the risk
// engine so the max-daily-loss / max-drawdown guards can trip. The simulator
// feeds per-round-trip realized net here via Simulator::Impl::fifo_roundtrip.
void TradeGateway::on_fill(const Fill& fill, Money realized_pnl_paise) {
    risk_.on_fill(fill, realized_pnl_paise);
}

}  // namespace arth