// Unit tests for components extracted in the SOLID refactor: the market-data
// feed, round-trip ledger, market-data loader, and verdict decider.
#include "test_framework.hpp"

#include "arth/backtest/market_loader.hpp"
#include "arth/backtest/round_trip_ledger.hpp"
#include "arth/backtest/verdict_decider.hpp"
#include "arth/market/market_data_feed.hpp"
#include "arth/market/market_types.hpp"
#include "arth/order.hpp"
#include "arth/strategy/momentum_strategy.hpp"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <fstream>
#include <string>

using namespace arth;

namespace {

// Build a valid single-level snapshot for a symbol at a price/mid.
OrderBookSnapshot snap(const std::string& sym, Money mid_px, int64_t ts) {
    OrderBookSnapshot s;
    s.symbol = sym;
    s.timestamp_us = ts;
    s.bid_levels[0].price_paise = mid_px - 1;
    s.bid_levels[0].quantity = 1000;
    s.ask_levels[0].price_paise = mid_px + 1;
    s.ask_levels[0].quantity = 1000;
    return s;
}

Fill fill(OrderId id, const std::string& sym, Side side, int64_t qty, Money px,
          int64_t ts, const std::string& strat = "t") {
    Fill f;
    f.order_id = id;
    f.symbol = sym;
    f.strategy = strat;
    f.side = side;
    f.quantity = qty;
    f.price_paise = px;
    f.timestamp_us = ts;
    f.gross_notional_paise = qty * px;
    return f;
}

}  // namespace

// ---------------------------------------------------------------------------
// MarketDataFeed (SRP: quote + market-state bookkeeping)
// ---------------------------------------------------------------------------
TEST(market_feed_tracks_books_and_baselines) {
    MarketDataFeed feed;
    EXPECT(!feed.has("S"));

    feed.update("S", snap("S", 10000, 1'000));
    EXPECT(feed.has("S"));
    EXPECT(feed.book("S").mid() == 10000);
    EXPECT(feed.mid("S").has_value() && *feed.mid("S") == 10000);
    // First observation: no previous price yet, reference time recorded.
    EXPECT(feed.market_state().last_price_paise.at("S") == 10000);
    EXPECT(feed.market_state().last_ts_us.at("S") == 1'000);
    EXPECT(feed.market_state().prev_price_paise.count("S") == 0);

    // Second observation rolls the prior price into the prev baseline.
    feed.update("S", snap("S", 10050, 2'000));
    EXPECT(feed.market_state().prev_price_paise.at("S") == 10000);
    EXPECT(feed.market_state().last_price_paise.at("S") == 10050);
    // The stale-data baseline must advance: the latest quote time is the
    // reference, not the first observation. Regression guard for the emplace
    // bug that left it pinned to the session's first tick.
    feed.update("S", snap("S", 10075, 3'500));
    EXPECT(feed.market_state().last_ts_us.at("S") == 3'500);
    EXPECT(feed.market_state().last_price_paise.at("S") == 10075);

    // Unknown symbol yields no mid.
    EXPECT(!feed.mid("ZZZ").has_value());
    EXPECT(!feed.has("ZZZ"));
}

// ---------------------------------------------------------------------------
// RoundTripLedger (SRP: FIFO round-trip accounting)
// ---------------------------------------------------------------------------
TEST(round_trip_ledger_fifo_accounting) {
    // A buy at 100 then a sell at 105 produces one round trip, gross 5*100.
    Money observed = 0;
    RoundTripLedger ledger(0.0, [&](const Fill& f, Money realized) {
        (void)f;
        observed = realized;
    });

    CostBreakdown zero_cost;
    ledger.record_fill(fill(1, "S", Side::BUY, 100, 10000, 1'000), zero_cost);
    EXPECT(ledger.round_trips() == 0);           // still open
    EXPECT(ledger.gross_pnl_paise() == 0);

    ledger.record_fill(fill(2, "S", Side::SELL, 100, 10500, 2'000), zero_cost);
    EXPECT(ledger.round_trips() == 1);
    EXPECT(ledger.gross_pnl_paise() == 50000);   // 100 * (10500 - 10000)
    EXPECT(ledger.net_pnl_paise() == 50000);
    EXPECT(ledger.trades().size() == 1);
    EXPECT(observed == 50000);                   // observer saw the realized net
}

TEST(round_trip_ledger_closes_daily_and_observes_net) {
    // Closing sells at a loss feeds a negative realized net into the observer.
    Money observed = 0;
    RoundTripLedger ledger(0.0, [&](const Fill&, Money realized) { observed = realized; });
    CostBreakdown c;
    ledger.record_fill(fill(1, "S", Side::BUY, 10, 10000, 1'000), c);
    ledger.record_fill(fill(2, "S", Side::SELL, 10, 9900, 2'000), c);
    EXPECT(ledger.gross_pnl_paise() == -1000);
    EXPECT(observed == -1000);
    // One day group for the round trip.
    EXPECT(ledger.daily_net().size() == 1);
}

// ---------------------------------------------------------------------------
// MarketDataLoader (SRP: market serialization parsing)
// ---------------------------------------------------------------------------
TEST(market_loader_parses_ndjson) {
    const std::string path = "/tmp/arth_test_market.ndjson";
    {
        std::ofstream o(path);
        o << R"({"ts":1000,"sym":"A","b":[[999,10]],"a":[[1001,10]],"p":1000,"pq":5})" << "\n";
        o << R"({"ts":2000,"sym":"A","b":[[998,10]],"a":[[1002,10]]})" << "\n";
        o << "not-json" << "\n";   // malformed line is skipped
        o << R"({"ts":3000,"sym":"B","b":[[99,1]],"a":[[101,1]],"p":100,"pq":1})" << "\n";
    }

    const auto events = MarketDataLoader::load(path);
    EXPECT(events.size() == 3);                  // malformed line skipped
    EXPECT(events[0].snapshot.symbol == "A");
    EXPECT(events[0].has_print);                 // trade print parsed
    EXPECT(events[0].print.price_paise == 1000);
    EXPECT(events[1].has_print == false);        // no print on second line
    std::remove(path.c_str());
}

// ---------------------------------------------------------------------------
// VerdictDecider (SRP: APPROVE/REJECT policy on headline metrics)
// ---------------------------------------------------------------------------
TEST(verdict_decider_rejects_few_trades) {
    auto d = VerdictDecider::decide(5, 1000, 2.0, 1.0, 5.0);
    EXPECT(d.verdict == "REJECT");
    EXPECT(!d.reasons.empty());
}

TEST(verdict_decider_rejects_nonpositive_net) {
    auto d = VerdictDecider::decide(100, 0, 2.0, 1.0, 5.0);
    EXPECT(d.verdict == "REJECT");
}

TEST(verdict_decider_rejects_low_profit_factor) {
    auto d = VerdictDecider::decide(100, 1000, 1.05, 1.0, 5.0);
    EXPECT(d.verdict == "REJECT");
}

TEST(verdict_decider_approves_good_profile) {
    auto d = VerdictDecider::decide(100, 100000, 2.5, 1.0, 5.0);
    EXPECT(d.verdict == "APPROVE");
}

// ---------------------------------------------------------------------------
// MomentumStrategy: executes with small lookbacks and exits when trend fades
// ---------------------------------------------------------------------------
namespace {
// Passive execution stub: records what the strategy asked to submit.
struct StubExec : IExecution {
    std::vector<Order> submitted;
    bool submit(Order o, Money /*exit*/) override {
        submitted.push_back(std::move(o));
        return true;
    }
    bool cancel(OrderId) override { return true; }
    int64_t position(const std::string&) const override { return 0; }
    OrderBookSnapshot snapshot(const std::string&) const override { return {}; }
    Money mid(const std::string&) const override { return 0; }
    const std::string& last_rejection() const override {
        static const std::string r;
        return r;
    }
};

MomentumStrategy make_momentum(int lookback, double entry_th, double exit_th) {
    StrategyConfig cfg;
    cfg.name = "t";
    cfg.clazz = "MomentumStrategy";
    cfg.symbols = {"S"};
    cfg.params = nlohmann::json{
        {"lookback", lookback}, {"entry_threshold", entry_th},
        {"exit_threshold", exit_th}, {"order_qty", 10}, {"max_position", 500}};
    return MomentumStrategy(cfg);
}
}  // namespace

// Regression: the old guard `st.mids.size() < max(lookback, 10)` deadlocked the
// momentum buffer (capped at `lookback`) for any lookback < 10, so a strategy
// with a short warm-up could never emit a signal. The floor now derives from
// the configured lookback.
TEST(momentum_signals_at_small_lookback) {
    MomentumStrategy strat = make_momentum(3, 0.5, 0.0);
    StubExec exec;
    int64_t ts = 1'000'000;
    // Three consecutive up ticks -> fraction up == 1.0 >= entry threshold.
    for (Money mid : {Money(10000), Money(10010), Money(10020)}) {
        strat.onMarketEvent(MarketEvent::quote_event(snap("S", mid, ts)), exec);
        ts += 1'000;
    }
    EXPECT(exec.submitted.size() == 1);
    EXPECT(exec.submitted[0].side == Side::BUY);
    EXPECT(exec.submitted[0].quantity == 10);
}

// The strategy holds while the trend holds and flattens once up-strength fades.
TEST(momentum_exits_when_trend_fades) {
    MomentumStrategy strat = make_momentum(3, 0.4, 0.4);
    StubExec exec;
    int64_t ts = 1'000'000;

    // Strong rally -> enter.
    for (Money mid : {Money(10000), Money(10020), Money(10040)}) {
        strat.onMarketEvent(MarketEvent::quote_event(snap("S", mid, ts)), exec);
        ts += 1'000;
    }
    EXPECT(exec.submitted.size() == 1);
    EXPECT(exec.submitted[0].side == Side::BUY);
    Fill f;
    f.order_id = exec.submitted[0].id;
    f.symbol = "S";
    f.strategy = "t";
    f.side = Side::BUY;
    f.quantity = 10;
    f.price_paise = 10010;
    f.timestamp_us = ts;
    strat.onFill(f);  // runtime reports the entry fill back to the strategy

    // Two down ticks bring up-fraction to 0.0 <= exit threshold -> flatten.
    strat.onMarketEvent(MarketEvent::quote_event(snap("S", 10020, ts)), exec);
    strat.onMarketEvent(MarketEvent::quote_event(snap("S", 10000, ts)), exec);
    EXPECT(exec.submitted.size() == 2);
    EXPECT(exec.submitted[1].side == Side::SELL);
    EXPECT(exec.submitted[1].quantity == 10);

    Fill ex;
    ex.order_id = exec.submitted[1].id;
    ex.symbol = "S";
    ex.strategy = "t";
    ex.side = Side::SELL;
    ex.quantity = 10;
    ex.price_paise = 10000;
    ex.timestamp_us = ts;
    strat.onFill(ex);

    // Flat book stays flat on further weakness: no new orders.
    strat.onMarketEvent(MarketEvent::quote_event(snap("S", 9980, ts)), exec);
    EXPECT(exec.submitted.size() == 2);
}
