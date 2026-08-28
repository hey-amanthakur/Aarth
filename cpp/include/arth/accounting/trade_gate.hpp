#pragma once

#include "arth/cost/cost_model.hpp"
#include "arth/market/market_types.hpp"
#include "arth/types.hpp"

#include <string>

namespace arth {

struct TradeProposal {
    std::string symbol;
    std::string strategy;
    Side side = Side::BUY;
    int64_t quantity = 0;
    Money entry_projection_paise = 0;  // mid-based expected entry (before slippage)
    Money exit_projection_paise = 0;   // mid-based projected exit
    int64_t timestamp_us = 0;
};

struct TradeDecision {
    bool approved = false;
    Money expected_gross_paise = 0;
    CostBreakdown expected_costs;
    Money expected_net_paise = 0;
    Money risk_buffer_paise = 0;
    double margin_ratio = 0.0;   // expected_net / expected_gross magnitude
    std::string reason;

    bool approved_with_margin() const {
        return approved && margin_ratio >= 0.0;
    }
};

// Implements the platform core rule:
//   ExpectedEdge(entry, exit) - costs - slippage - taxes > risk buffer  ->  TRADE
//   otherwise                                                          ->  NO TRADE
class TradeGate {
public:
    TradeGate() = default;
    // cost_model prices both legs; tax_rate is the provisional provision rate.
    TradeGate(const CostModel& cost_model, double tax_rate = 0.0)
        : cost_model_(&cost_model), tax_rate_(tax_rate) {}

    // half_spread_paise is the expected cost of crossing the spread per share
    // per leg (typically ask-mid for a buy, bid-mid for a sell).
    TradeDecision evaluate(const TradeProposal& prop, Money half_spread_paise,
                           Money risk_buffer_paise) const;

    // Convenience overload using a live book snapshot for half-spread.
    TradeDecision evaluate(const TradeProposal& prop, const OrderBookSnapshot& book,
                           Money risk_buffer_paise) const {
        return evaluate(prop, book.spread_paise() / 2, risk_buffer_paise);
    }

private:
    const CostModel* cost_model_;
    double tax_rate_;
};

}  // namespace arth