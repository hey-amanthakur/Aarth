#pragma once

#include "arth/types.hpp"

#include <string>
#include <vector>

namespace arth {

// Decides the platform verdict for a backtest from its headline metrics.
//
// Single responsibility: encode the APPROVE/REJECT policy. Operates on plain
// values (not the BacktestReport struct) so it is decoupled from the simulator
// and trivially unit-testable (SRP + DIP).
class VerdictDecider {
public:
    struct Decision {
        std::string verdict;   // "APPROVE" | "REJECT"
        std::vector<std::string> reasons;
    };

    static Decision decide(int trades, Money net_after_tax_paise,
                           double profit_factor, double sharpe,
                           double max_drawdown_pct);
};

}  // namespace arth
