#include "arth/backtest/verdict_decider.hpp"

#include <string>

namespace arth {

VerdictDecider::Decision VerdictDecider::decide(int trades, Money net_after_tax_paise,
                                                double profit_factor, double sharpe,
                                                double max_drawdown_pct) {
    const int min_trades = 20;
    Decision d;
    if (trades < min_trades) {
        d.verdict = "REJECT";
        d.reasons.push_back("insufficient trades (" + std::to_string(trades) + ")");
    } else if (net_after_tax_paise <= 0) {
        d.verdict = "REJECT";
        d.reasons.push_back("net after-tax P&L is not positive");
    } else if (profit_factor < 1.1) {
        d.verdict = "REJECT";
        d.reasons.push_back("profit factor too close to 1");
    } else if (sharpe < 0.3) {
        d.verdict = "REJECT";
        d.reasons.push_back("sharpe below deployment threshold");
    } else if (max_drawdown_pct >= 12.0) {
        d.verdict = "REJECT";
        d.reasons.push_back("max drawdown exceeds threshold");
    } else {
        d.verdict = "APPROVE";
        d.reasons.push_back("expected net edge clears costs; risk acceptable");
    }
    return d;
}

}  // namespace arth
