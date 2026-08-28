#pragma once

#include "arth/cost/cost_model.hpp"
#include "arth/order.hpp"
#include "arth/types.hpp"

namespace arth {

// Full accounting of a round-trip trade: gross, every cost component per leg,
// slippage, tax provision, and the resulting after-tax net P&L.
struct RoundTripPnl {
    std::string symbol;
    std::string strategy;
    int64_t quantity = 0;
    Money entry_fill_paise = 0;
    Money exit_fill_paise = 0;

    Money gross_pnl_paise = 0;

    CostBreakdown entry_costs;
    CostBreakdown exit_costs;
    CostBreakdown slippage_costs;

    Money total_costs_paise() const {
        return entry_costs.total_paise() + exit_costs.total_paise();
    }
    Money attributable_costs_paise() const {
        // Entry+exit costs; slippage embedded in gross is reported separately.
        return total_costs_paise();
    }
    Money net_pnl_paise() const {
        return gross_pnl_paise - entry_costs.total_paise() - exit_costs.total_paise();
    }
    Money tax_provision_paise = 0;
    Money net_after_tax_paise() const { return net_pnl_paise() - tax_provision_paise; }
};

// Pure stateless round-trip accounting over two fills. Short positions are
// supported (side of the ENTRY fill decides direction).
RoundTripPnl compute_roundtrip_pnl(const Fill& entry, const Fill& exit,
                                   const CostModel& cost_model,
                                   double provisional_tax_rate = 0.0);

inline json to_json(const RoundTripPnl& p) {
    json j = {
        {"symbol", p.symbol},
        {"strategy", p.strategy},
        {"quantity", p.quantity},
        {"entry_fill", to_rupees(p.entry_fill_paise)},
        {"exit_fill", to_rupees(p.exit_fill_paise)},
        {"gross_pnl", to_rupees(p.gross_pnl_paise)},
        {"entry_costs", to_json(p.entry_costs)},
        {"exit_costs", to_json(p.exit_costs)},
        {"total_costs", to_rupees(p.total_costs_paise())},
        {"net_pnl", to_rupees(p.net_pnl_paise())},
        {"tax_provision", to_rupees(p.tax_provision_paise)},
        {"net_after_tax", to_rupees(p.net_after_tax_paise())}
    };
    return j;
}

}  // namespace arth