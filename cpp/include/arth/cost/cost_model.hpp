#pragma once

#include "arth/cost/charges.hpp"
#include "arth/order.hpp"
#include "arth/types.hpp"

#include <cmath>
#include <string>
#include <vector>

namespace arth {

// Itemised reduction of gross P&L. Every component is a paise amount.
struct CostBreakdown {
    Money brokerage_paise = 0;
    Money stt_paise = 0;
    Money exchange_fee_paise = 0;
    Money sebi_fee_paise = 0;
    Money stamp_duty_paise = 0;
    Money gst_paise = 0;
    Money slippage_paise = 0;  // filled only when a reference price is available

    Money total_paise() const {
        return brokerage_paise + stt_paise + exchange_fee_paise + sebi_fee_paise +
               stamp_duty_paise + gst_paise + slippage_paise;
    }

    CostBreakdown& operator+=(const CostBreakdown& o) {
        brokerage_paise += o.brokerage_paise;
        stt_paise += o.stt_paise;
        exchange_fee_paise += o.exchange_fee_paise;
        sebi_fee_paise += o.sebi_fee_paise;
        stamp_duty_paise += o.stamp_duty_paise;
        gst_paise += o.gst_paise;
        slippage_paise += o.slippage_paise;
        return *this;
    }
};

inline json to_json(const CostBreakdown& c) {
    return {
        {"brokerage", to_rupees(c.brokerage_paise)},
        {"stt", to_rupees(c.stt_paise)},
        {"exchange_fee", to_rupees(c.exchange_fee_paise)},
        {"sebi_fee", to_rupees(c.sebi_fee_paise)},
        {"stamp_duty", to_rupees(c.stamp_duty_paise)},
        {"gst", to_rupees(c.gst_paise)},
        {"slippage", to_rupees(c.slippage_paise)},
        {"total", to_rupees(c.total_paise())}
    };
}

// GST applies to the sum of brokerage + exchange charges + SEBI fees
// (the base named in every current India config).
inline CostBreakdown compute_leg_costs(const ChargeConfig& cfg, const Trade& t) {
    CostBreakdown c;
    if (t.turnover_paise <= 0 || t.quantity <= 0) return c;

    const long double turnover = static_cast<long double>(t.turnover_paise);

    switch (cfg.brokerage_type) {
        case ChargeConfig::BrokerageType::PER_TRADE_MIN: {
            Money pct = static_cast<Money>(std::llround(turnover * cfg.brokerage_pct));
            c.brokerage_paise = std::min(pct, cfg.brokerage_flat_paise);
            break;
        }
        case ChargeConfig::BrokerageType::PERCENTAGE:
            c.brokerage_paise = static_cast<Money>(std::llround(turnover * cfg.brokerage_pct));
            break;
        case ChargeConfig::BrokerageType::FLAT:
            c.brokerage_paise = cfg.brokerage_flat_paise;
            break;
        case ChargeConfig::BrokerageType::NONE:
            c.brokerage_paise = 0;
            break;
    }

    const double stt_rate = (t.side == Side::SELL) ? cfg.stt_sell_pct : cfg.stt_buy_pct;
    c.stt_paise = static_cast<Money>(std::llround(turnover * stt_rate));

    c.exchange_fee_paise = static_cast<Money>(std::llround(turnover * cfg.exchange_txn_pct));

    // SEBI: turnover (in rupees) / 1e7 * fee per crore. fee_per_crore is paise.
    const long double turnover_rupees = turnover / 100.0L;
    const long double crores = turnover_rupees / 1e7L;
    c.sebi_fee_paise = static_cast<Money>(std::llround(crores * cfg.sebi_per_crore_paise));

    const double stamp_rate = (t.side == Side::BUY) ? cfg.stamp_buy_pct : cfg.stamp_sell_pct;
    c.stamp_duty_paise = static_cast<Money>(std::llround(turnover * stamp_rate));

    c.gst_paise = 0;
    if (cfg.gst_rate > 0.0) {
        long double base_total = 0.0L;
        base_total += static_cast<long double>(c.brokerage_paise);
        base_total += static_cast<long double>(c.exchange_fee_paise);
        base_total += static_cast<long double>(c.sebi_fee_paise);
        c.gst_paise = static_cast<Money>(std::llround(base_total * cfg.gst_rate));
    }
    return c;
}

// Configurable cost model following  CostModel::calculate(Trade).
class CostModel {
public:
    virtual ~CostModel() = default;
    virtual CostBreakdown calculate(const Trade& trade) const = 0;
    virtual const ChargeConfig& config() const = 0;
};

// India cost model: a single versioned ChargeConfig for a trade on a given day.
class IndiaCostModel : public CostModel {
public:
    explicit IndiaCostModel(ChargeConfig cfg) : cfg_(std::move(cfg)) {}

    CostBreakdown calculate(const Trade& trade) const override {
        return compute_leg_costs(cfg_, trade);
    }
    const ChargeConfig& config() const override { return cfg_; }

private:
    ChargeConfig cfg_;
};

}  // namespace arth