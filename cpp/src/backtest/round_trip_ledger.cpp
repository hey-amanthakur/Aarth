#include "arth/backtest/round_trip_ledger.hpp"

#include "arth/types.hpp"

#include <algorithm>
#include <cmath>

namespace arth {

namespace {
constexpr int64_t kDayUs = 86'400'000'000LL;  // one day in microseconds
}

void RoundTripLedger::record_fill(const Fill& f, const CostBreakdown& fill_cost) {
    auto& dq = legs_[f.symbol];
    const int64_t day = f.timestamp_us / kDayUs;
    int64_t need = f.quantity;

    const bool closes_long = (f.side == Side::SELL);

    while (need > 0 && !dq.empty() &&
           dq.front().entry_side == (closes_long ? Side::BUY : Side::SELL)) {
        Leg& leg = dq.front();
        const int64_t take = std::min<int64_t>(leg.qty, need);
        const double entry_ratio = take / static_cast<double>(leg.qty);
        const double exit_ratio = take / static_cast<double>(f.quantity);

        Money gross;
        if (closes_long) {
            gross = mul_money(take, f.price_paise - leg.px);
        } else {
            gross = mul_money(take, leg.px - f.price_paise);
        }
        const Money entry_share = static_cast<Money>(std::llround(
            static_cast<long double>(leg.cost.total_paise()) * entry_ratio));
        const Money exit_share = static_cast<Money>(std::llround(
            static_cast<long double>(fill_cost.total_paise()) * exit_ratio));
        const Money net_trade = gross - entry_share - exit_share;

        gross_total_ += gross;
        daily_net_[day] += net_trade;
        cost_total_ += fill_cost;

        // Realized net for this closed leg feeds the risk engine so the
        // max-daily-loss / max-drawdown guards can arm from real P&L.
        if (observer_) observer_(f, net_trade);

        json rt;
        rt["symbol"] = f.symbol;
        rt["strategy"] = f.strategy;
        rt["quantity"] = take;
        rt["entry_price"] = to_rupees(leg.px);
        rt["exit_price"] = to_rupees(f.price_paise);
        rt["timestamp"] = unix_to_iso8601(f.timestamp_us);
        // Money stays in integer paise in-machine; the *_paise fields are the
        // exact accounting figures and rupees doubles are display-only. Never
        // feed the doubles back through rupees() (double->Money round-trip).
        rt["gross"] = to_rupees(gross);
        rt["gross_paise"] = gross;

        auto share_cost = [&](const CostBreakdown& base, double ratio) {
            CostBreakdown s;
            s.brokerage_paise = static_cast<Money>(std::llround(base.brokerage_paise * ratio));
            s.stt_paise = static_cast<Money>(std::llround(base.stt_paise * ratio));
            s.exchange_fee_paise = static_cast<Money>(std::llround(base.exchange_fee_paise * ratio));
            s.sebi_fee_paise = static_cast<Money>(std::llround(base.sebi_fee_paise * ratio));
            s.stamp_duty_paise = static_cast<Money>(std::llround(base.stamp_duty_paise * ratio));
            s.gst_paise = static_cast<Money>(std::llround(base.gst_paise * ratio));
            return s;
        };
        rt["entry_costs"] = to_json(share_cost(leg.cost, entry_ratio));
        rt["exit_costs"] = to_json(share_cost(fill_cost, exit_ratio));
        rt["costs_total"] = to_rupees(entry_share + exit_share);
        rt["costs_total_paise"] = entry_share + exit_share;
        rt["net"] = to_rupees(net_trade);
        rt["net_paise"] = net_trade;
        if (net_trade > 0) {
            const Money tax = static_cast<Money>(std::llround(
                static_cast<long double>(net_trade) * tax_rate_));
            rt["tax_provision"] = to_rupees(tax);
            rt["tax_provision_paise"] = tax;
            rt["net_after_tax"] = to_rupees(net_trade - tax);
            rt["net_after_tax_paise"] = net_trade - tax;
            tax_total_ += tax;
        } else {
            rt["tax_provision"] = to_rupees(0);
            rt["tax_provision_paise"] = 0;
            rt["net_after_tax"] = to_rupees(net_trade);
            rt["net_after_tax_paise"] = net_trade;
        }
        trades_.push_back(std::move(rt));

        need -= take;
        leg.qty -= take;
        if (leg.qty <= 0) dq.pop_front();
    }

    if (need > 0) {
        // The leg inherits the fill's own side: a BUY fill opens a long leg,
        // a SELL fill opens a short leg. A later opposite fill matches it.
        Leg l{need, f.price_paise, f.side, fill_cost, f.timestamp_us, f.strategy};
        dq.push_back(l);
    }
}

}  // namespace arth
