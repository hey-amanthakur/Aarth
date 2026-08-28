#include "arth/accounting/pnl.hpp"

namespace arth {

RoundTripPnl compute_roundtrip_pnl(const Fill& entry, const Fill& exit,
                                   const CostModel& cost_model,
                                   double provisional_tax_rate) {
    RoundTripPnl p;
    p.symbol = entry.symbol;
    p.strategy = entry.strategy;
    p.quantity = std::min(entry.quantity, exit.quantity);
    p.entry_fill_paise = entry.price_paise;
    p.exit_fill_paise = exit.price_paise;

    const bool long_leg = entry.side == Side::BUY;
    if (long_leg) {
        p.gross_pnl_paise = mul_money(p.quantity, exit.price_paise - entry.price_paise);
    } else {
        p.gross_pnl_paise = mul_money(p.quantity, entry.price_paise - exit.price_paise);
    }

    Trade te{entry.order_id, entry.symbol, entry.strategy, entry.side,
             entry.quantity, entry.price_paise, entry.gross_notional_paise, entry.timestamp_us};
    Trade tx{exit.order_id, exit.symbol, exit.strategy, exit.side,
             exit.quantity, exit.price_paise, exit.gross_notional_paise, exit.timestamp_us};

    p.entry_costs = cost_model.calculate(te);
    p.exit_costs = cost_model.calculate(tx);

    if (provisional_tax_rate > 0.0 && p.net_pnl_paise() > 0) {
        p.tax_provision_paise = static_cast<Money>(
            std::llround(static_cast<long double>(p.net_pnl_paise()) * provisional_tax_rate));
    }
    return p;
}

}  // namespace arth