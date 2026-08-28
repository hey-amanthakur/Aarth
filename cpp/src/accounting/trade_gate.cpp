#include "arth/accounting/trade_gate.hpp"

#include <cmath>

namespace arth {

TradeDecision TradeGate::evaluate(const TradeProposal& prop, Money half_spread_paise,
                                  Money risk_buffer_paise) const {
    TradeDecision d;
    d.risk_buffer_paise = risk_buffer_paise;

    if (prop.quantity <= 0) {
        d.reason = "non-positive quantity";
        return d;
    }
    if (prop.entry_projection_paise <= 0 || prop.exit_projection_paise <= 0) {
        d.reason = "missing price projection";
        return d;
    }
    if (half_spread_paise < 0) half_spread_paise = 0;

    const bool long_leg = prop.side == Side::BUY;
    // ExpectedEdge is measured between the mid projections. Crossing the
    // spread on both legs is a slippage *cost* (reported in the breakdown),
    // never part of the gross edge — otherwise the half-spread would be
    // charged twice (once inside the fill prices, once as slippage).
    const Money entry_fill = prop.entry_projection_paise;
    const Money exit_fill = prop.exit_projection_paise;

    d.expected_gross_paise =
        prop.quantity * (long_leg ? (exit_fill - entry_fill) : (entry_fill - exit_fill));

    Trade te{0, prop.symbol, prop.strategy, prop.side, prop.quantity, entry_fill,
             entry_fill * prop.quantity, prop.timestamp_us};
    Trade tx{0, prop.symbol, prop.strategy, opposite(prop.side), prop.quantity, exit_fill,
             exit_fill * prop.quantity, prop.timestamp_us};

    d.expected_costs = cost_model_->calculate(te);
    d.expected_costs += cost_model_->calculate(tx);
    d.expected_costs.slippage_paise = 2 * half_spread_paise * prop.quantity;

    const long double gross = static_cast<long double>(d.expected_gross_paise);
    const long double costs = static_cast<long double>(d.expected_costs.total_paise());
    d.expected_net_paise = static_cast<Money>(gross - costs);

    // Tax is provisioned on the exact (unrounded) net base, rounded at the end.
    Money taxes = 0;
    if (tax_rate_ > 0.0 && d.expected_net_paise > 0) {
        taxes = static_cast<Money>(std::llround((gross - costs) * tax_rate_));
    }
    d.expected_net_paise -= taxes;

    d.margin_ratio = gross == 0.0L ? 0.0 : static_cast<double>(d.expected_net_paise / gross);

    if (d.expected_net_paise > risk_buffer_paise) {
        d.approved = true;
        d.reason = "expected net edge clears costs + risk buffer";
    } else {
        d.approved = false;
        d.reason = "expected net edge <= costs + risk buffer (NO TRADE)";
    }
    return d;
}

}  // namespace arth