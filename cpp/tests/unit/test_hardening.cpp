// Regression tests for correctness fixes in the risk engine, order manager,
// money arithmetic and the cost-aware trade gate.
#include "test_framework.hpp"

#include "arth/accounting/portfolio.hpp"
#include "arth/accounting/trade_gate.hpp"
#include "arth/cost/charges.hpp"
#include "arth/cost/cost_model.hpp"
#include "arth/execution/broker.hpp"
#include "arth/order.hpp"
#include "arth/risk/risk_engine.hpp"
#include "arth/types.hpp"

#include <nlohmann/json.hpp>

using namespace arth;
using nlohmann::json;

namespace {

ChargeConfig zero_cost_config() {
    return ChargeConfig::from_json(json::parse(R"({
        "charge_model_version": "T",
        "instrument": "EQUITY_INTRADAY",
        "exchange": "NSE",
        "effective_from": "2026-04-01",
        "brokerage": {"type": "none"},
        "stt": {"buy": 0.0, "sell": 0.0},
        "exchange_transaction": {"percentage": 0.0},
        "sebi_fee": {"per_crore_paise": 0},
        "stamp_duty": {"buy": 0.0, "sell": 0.0},
        "gst": {"rate": 0.0}
    })"));
}

// Stub venue/sink for OrderManager tests.
struct NullBroker : IBroker {
    Ack place(const Order&, FillCallback) override { return {true, "", 0}; }
    bool cancel(OrderId) override { return true; }
    std::string name() const override { return "null"; }
};
struct NullSink : IOrderSink {
    int updates = 0;
    void on_fill(const Fill&) override {}
    void on_order_update(const Order&) override { ++updates; }
};

}  // namespace

// ---------------------------------------------------------------------------
// money arithmetic: saturated multiply must never silently wrap
// ---------------------------------------------------------------------------
TEST(mul_money_saturates_on_overflow) {
    // 3e9 * 4e9 = 1.2e19 > INT64_MAX -> clamp, not wrap.
    EXPECT_EQ(mul_money(3'000'000'000LL, 4'000'000'000LL), INT64_MAX);
    EXPECT_EQ(mul_money(-3'000'000'000LL, 4'000'000'000LL), INT64_MIN);
    // In-range products are exact.
    EXPECT_EQ(mul_money(100, 10000), 1'000'000);
    EXPECT_EQ(mul_money(-5, 7), -35);
    // Zero boundary.
    EXPECT_EQ(mul_money(0, INT64_MAX), 0);
}

// ---------------------------------------------------------------------------
// risk: MARKET-order notional is now enforced (no limit_price==0 bypass)
// ---------------------------------------------------------------------------
TEST(risk_enforces_notional_for_market_order) {
    RiskLimits l;
    l.max_order_notional_paise = 1000;  // Rs 10
    RiskEngine risk(l, rupees(1'000'000));
    Portfolio pf;
    MarketStateSnapshot mkt;

    Order mo;
    mo.symbol = "S"; mo.strategy = "s"; mo.side = Side::BUY;
    mo.quantity = 100;
    mo.type = OrderType::MARKET;
    mo.limit_price_paise = 0;  // the old code turned this into notional 0

    // True notional (quantity * mid) exceeds the cap -> reject.
    RiskEngine::Verdict v1 = risk.approve_new_order(mo, pf, mkt, 100 * 50000, 0, 0);
    EXPECT(!v1.approved);

    // A small notional passes the notional gate.
    RiskEngine::Verdict v2 = risk.approve_new_order(mo, pf, mkt, 100 * 5, 0, 0);
    EXPECT(v2.approved);
}

// ---------------------------------------------------------------------------
// risk: max_daily_loss arms once realized P&L feedback flows in
// ---------------------------------------------------------------------------
TEST(risk_max_daily_loss_arms_via_feedback) {
    RiskLimits l;
    l.max_daily_loss_paise = 5000;  // Rs 50
    l.max_drawdown_pct = 0;
    RiskEngine risk(l, rupees(1'000'000));
    Portfolio pf;
    MarketStateSnapshot mkt;

    Order o;
    o.symbol = "S"; o.strategy = "s"; o.side = Side::BUY;
    o.quantity = 1; o.limit_price_paise = 10000;

    Fill f;
    f.order_id = 1; f.symbol = "S"; f.strategy = "s";
    f.side = Side::SELL; f.quantity = 1; f.price_paise = 10000;

    EXPECT(risk.approve_new_order(o, pf, mkt, 10000, 0, 0).approved);
    // Realize -Rs 100 -> exceeds the -Rs 50 daily-loss cap -> reject next order.
    risk.on_fill(f, -10000);
    EXPECT(!risk.approve_new_order(o, pf, mkt, 10000, 0, 0).approved);
    EXPECT(risk.realized_today_paise() <= -5000);
}

// ---------------------------------------------------------------------------
// risk: stale / jump / volatility market guards compare against baselines
// ---------------------------------------------------------------------------
TEST(risk_market_guard_detects_stale_and_jump) {
    RiskLimits l;
    l.stale_data_timeout_ms = 100;
    l.max_tick_jump_pct = 100.0;   // isolate the volatility guard for the last check
    l.volatility_limit_pct = 30.0;
    RiskEngine risk(l, rupees(1'000'000));

    MarketStateSnapshot mkt;
    mkt.last_ts_us["S"] = 1'000'000;          // reference time baseline
    mkt.last_price_paise["S"] = 10800;        // previous tick
    mkt.prev_price_paise["S"] = 10000;        // intraday baseline

    // Fresh, modest move against the previous tick -> ok.
    EXPECT(risk.approve_market("S", 10900, 1'100'000, mkt).approved);

    // Feed gap beyond the timeout versus the reference time -> stale.
    EXPECT(!risk.approve_market("S", 10000, 1'000'001 + 100 * 1000, mkt).approved);

    // Huge single-tick jump -> reject.
    EXPECT(!risk.approve_market("S", 20000, 1'200'000, mkt).approved);

    // Move that breaches the intraday volatility cap but is a small jump from
    // the previous tick -> still rejected by the volatility guard.
    MarketStateSnapshot gap = mkt;
    gap.last_ts_us["S"] = 2'000'000;
    gap.last_price_paise["S"] = 15500;
    EXPECT(!risk.approve_market("S", 16000, 2'300'000, gap).approved);
}

// ---------------------------------------------------------------------------
// order manager: fills update stored order status / filled quantity
// ---------------------------------------------------------------------------
TEST(order_manager_tracks_fills_on_stored_order) {
    NullBroker broker;
    NullSink sink;
    OrderManager oms(broker, sink, 0);

    Order o;
    o.symbol = "S"; o.strategy = "s"; o.side = Side::BUY;
    o.quantity = 50; o.limit_price_paise = 10000;
    EXPECT(oms.submit(o, nullptr));

    Fill f;
    f.order_id = o.id; f.symbol = "S"; f.strategy = "s";
    f.side = Side::BUY; f.quantity = 30; f.price_paise = 10000;

    oms.on_fill(f);
    const Order* stored = oms.find(o.id);
    EXPECT(stored != nullptr);
    EXPECT(stored->filled_quantity == 30);
    EXPECT(stored->status == OrderStatus::PARTIALLY_FILLED);

    // Completing the fill marks the order FILLED and inactive.
    Fill f2 = f;
    f2.quantity = 20;
    oms.on_fill(f2);
    const Order* done = oms.find(o.id);
    EXPECT(done->filled_quantity == 50);
    EXPECT(done->status == OrderStatus::FILLED);
    EXPECT(!done->is_active());
}

// ---------------------------------------------------------------------------
// trade gate: tax is provisioned on the exact (unrounded) net, not a rounded base
// ---------------------------------------------------------------------------
TEST(trade_gate_tax_provides_on_unrounded_net) {
    IndiaCostModel cm(zero_cost_config());  // zero costs -> net == gross
    TradeGate gate(cm, 0.15);
    TradeProposal prop;
    prop.symbol = "S"; prop.strategy = "s"; prop.side = Side::BUY;
    prop.quantity = 1;
    prop.entry_projection_paise = 10000;
    prop.exit_projection_paise = 10052;  // gross = 52 paise, costs = 0

    TradeDecision d = gate.evaluate(prop, 0 /*half spread*/, 0);
    EXPECT(d.approved);
    // Pre-tax net = 52 paise. Tax = llround(52 * 0.15) = llround(7.8) = 8.
    // (The old code rounded the base first: llround(52)*0.15 = 7, truncated.)
    // Correct net-after-tax = 52 - 8 = 44 paise.
    EXPECT_EQ(d.expected_net_paise, 44);
}
