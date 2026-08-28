// Unit tests for the India cost model + trade gate.
#include "test_framework.hpp"

#include "arth/accounting/trade_gate.hpp"
#include "arth/cost/charges.hpp"
#include "arth/cost/cost_model.hpp"
#include "arth/order.hpp"

#include <nlohmann/json.hpp>
#include <string>

using namespace arth;
using nlohmann::json;

namespace {

ChargeConfig intraday_config() {
    return ChargeConfig::from_json(json::parse(R"({
        "charge_model_version": "T",
        "instrument": "EQUITY_INTRADAY",
        "exchange": "NSE",
        "effective_from": "2026-04-01",
        "brokerage": {"type": "per_trade_min", "percentage": 0.0003, "flat_paise": 2000},
        "stt": {"buy": 0.0, "sell": 0.00025},
        "exchange_transaction": {"percentage": 0.0000307},
        "sebi_fee": {"per_crore_paise": 1000},
        "stamp_duty": {"buy": 0.00003, "sell": 0.0},
        "gst": {"rate": 0.18}
    })"));
}

}  // namespace

TEST(cost_model_buy_sell_symmetry) {
    IndiaCostModel cm(intraday_config());
    // Buy 100 @ 100.00 and sell 100 @ 100.00 must have net P&L < 0 because
    // transaction costs exist even with zero gross.
    Trade buy{1, "TEST", "s", Side::BUY, 100, 10000, 1000000, 0};
    Trade sell{2, "TEST", "s", Side::SELL, 100, 10000, 1000000, 0};
    CostBreakdown cb = cm.calculate(buy);
    CostBreakdown cs = cm.calculate(sell);
    // Brokerage should be capped at Rs 20 per side.
    EXPECT(cb.brokerage_paise <= 2000);
    EXPECT(cb.stt_paise == 0);             // no STT on buy intraday
    EXPECT(cs.stt_paise > 0);              // STT on sell
    EXPECT(cb.exchange_fee_paise > 0);
    EXPECT(cb.gst_paise > 0);
    const Money total = cb.total_paise() + cs.total_paise();
    EXPECT(total > 0);
}

TEST(cost_model_stt_only_on_sell) {
    IndiaCostModel cm(intraday_config());
    Trade sell{1, "TEST", "s", Side::SELL, 1000, 10000, 10000000, 0};
    const long double turnover = 1'000'000.0L;  // paise * qty = notional in paise (10000000)
    const long double expected_stt = std::llround(10000000 * 0.00025L);
    CostBreakdown c = cm.calculate(sell);
    EXPECT(c.stt_paise == static_cast<Money>(expected_stt));
    (void)turnover;
}

TEST(cost_model_sebi_fee_per_crore) {
    IndiaCostModel cm(intraday_config());
    // Turnover = Rs 1 crore => SEBI fee = Rs 10 = 1000 paise.
    Trade buy{1, "TEST", "s", Side::BUY, 10000, 100000, 1000000000, 0};  // Rs 1,00,00,000 = 1 crore
    CostBreakdown c = cm.calculate(buy);
    EXPECT(c.sebi_fee_paise == 1000);
}

TEST(trade_gate_refuses_costless_zero_gross) {
    IndiaCostModel cm(intraday_config());
    TradeGate gate(cm, 0.0);
    TradeProposal prop;
    prop.symbol = "TEST";
    prop.strategy = "s";
    prop.side = Side::BUY;
    prop.quantity = 100;
    prop.entry_projection_paise = 10000;
    prop.exit_projection_paise = 10000;  // no gross edge
    TradeDecision d = gate.evaluate(prop, 5 /*half spread paise*/, 0);
    EXPECT(!d.approved);
    // The expected net must be negative after costs.
    EXPECT(d.expected_net_paise < 0);
    EXPECT(d.expected_costs.total_paise() > 0);
}

TEST(trade_gate_trades_when_edge_clears_costs) {
    IndiaCostModel cm(intraday_config());
    TradeGate gate(cm, 0.0);
    TradeProposal prop;
    prop.symbol = "TEST";
    prop.strategy = "s";
    prop.side = Side::BUY;
    prop.quantity = 100;
    prop.entry_projection_paise = 10000;
    // Large projected edge so it clears costs despite a wide half-spread.
    prop.exit_projection_paise = 10100;
    TradeDecision d = gate.evaluate(prop, 10, 0);
    EXPECT(d.approved);
    EXPECT(d.expected_net_paise > 0);
    EXPECT(d.expected_gross_paise > 0);
}

TEST(trade_gate_respects_risk_buffer) {
    IndiaCostModel cm(intraday_config());
    TradeGate gate(cm, 0.0);
    TradeProposal prop;
    prop.symbol = "TEST";
    prop.strategy = "s";
    prop.side = Side::BUY;
    prop.quantity = 100;
    prop.entry_projection_paise = 10000;
    prop.exit_projection_paise = 10045;
    // A risk buffer larger than the expected net rejects the trade.
    TradeDecision tiny = gate.evaluate(prop, 5, 0);
    TradeDecision big = gate.evaluate(prop, 5, rupees(1000));
    if (tiny.approved) {
        EXPECT(!big.approved);
    }
}

