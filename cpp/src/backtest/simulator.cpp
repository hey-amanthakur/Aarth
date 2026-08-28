#include "arth/backtest/simulator.hpp"

#include "arth/backtest/latency_model.hpp"
#include "arth/backtest/market_loader.hpp"
#include "arth/backtest/matching_engine.hpp"
#include "arth/backtest/round_trip_ledger.hpp"
#include "arth/backtest/verdict_decider.hpp"
#include "arth/cost/cost_model.hpp"
#include "arth/execution/gateway.hpp"
#include "arth/market/market_data_feed.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <queue>

namespace arth {

using nlohmann::json;

// ---------------------------------------------------------------------------

struct Simulator::Impl {
    BacktestParams p;

    class SimBroker;
    class FillSink;

    std::unique_ptr<LatencyModel> latency;
    std::unique_ptr<MatchingEngine> matching;
    RiskEngine risk;
    Portfolio portfolio;

    std::unique_ptr<IndiaCostModel> cost_model;
    TradeGate gate;
    std::unique_ptr<FillSink> sink;
    std::unique_ptr<SimBroker> broker;
    std::unique_ptr<OrderManager> oms;
    std::unique_ptr<MarketDataFeed> feed;
    std::unique_ptr<TradeGateway> gateway;
    std::unique_ptr<IStrategy> strategy;

    std::map<std::string, OrderBookSnapshot> books;

    // Event queue.
    enum class EvKind { MARKET, ACTIVATE, CANCEL };
    struct Ev {
        int64_t t = 0;
        uint64_t seq = 0;
        EvKind kind = EvKind::MARKET;
        std::shared_ptr<MarketEvent> mev;
        OrderId oid = 0;
    };
    struct EvCmp {
        bool operator()(const Ev& x, const Ev& y) const {
            if (x.t != y.t) return x.t > y.t;  // min-heap on time
            return x.seq > y.seq;              // then on submission order
        }
    };
    std::priority_queue<Ev, std::vector<Ev>, EvCmp> pq;
    uint64_t seqctr = 2;

    BacktestReport report_;
    std::vector<json> fills_json_;
    std::vector<json> orders_json_;

    // Round-trip accounting: FIFO attribution, totals, per-day series, trade
    // records. Extracted from the simulator so accounting has one owner (SRP).
    std::unique_ptr<RoundTripLedger> ledger;

    Money slip_total = 0;

    explicit Impl(BacktestParams params)
        : p(std::move(params)), risk(make_risk_limits(p), p.initial_capital_paise) {}

    const std::vector<json>& fills() const { return fills_json_; }
    const std::vector<json>& orders() const { return orders_json_; }
    const std::vector<json>& trades() const { return ledger->trades(); }

    Impl() = delete;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    void init();
    void run_all();
    void on_order_update(const Order& o);
    void account_fill(const Fill& f, Money ref_mid);
    void close_open_positions(bool* placed_any);
    void finalize_report();
    void decide_verdict();

    RiskLimits make_risk_limits(const BacktestParams& p);

    // Nested execution venue.
    class SimBroker final : public IBroker {
    public:
        explicit SimBroker(Impl* impl) : impl_(impl) {}
        Ack place(const Order& order) override {
            if (impl_->latency->dropped()) return {false, "reconnect", 0};
            const int64_t act = order.requested_at_us + impl_->latency->sample();
            Ev e;
            e.t = act;
            e.seq = impl_->seqctr++;
            e.kind = EvKind::ACTIVATE;
            e.oid = order.id;
            impl_->pq.push(e);
            return {true, "", order.id};
        }
        bool cancel(OrderId id) override {
            Ev e;
            e.t = impl_->latency->sample();
            e.seq = impl_->seqctr++;
            e.kind = EvKind::CANCEL;
            e.oid = id;
            impl_->pq.push(e);
            return true;
        }
        std::string name() const override { return "sim"; }
    private:
        Impl* impl_;
    };

    class FillSink final : public IOrderSink {
    public:
        explicit FillSink(Impl* impl) : impl_(impl) {}
        void on_fill(const Fill& /*fill*/) override {}
        void on_order_update(const Order& o) override { impl_->on_order_update(o); }
    private:
        Impl* impl_;
    };
};

RiskLimits Simulator::Impl::make_risk_limits(const BacktestParams& p) {
    RiskLimits r;
    // Read risk limits from the JSON config when provided; otherwise fall back
    // to the (conservative) struct defaults. No silent override is applied.
    if (!p.risk_config_path.empty()) {
        std::ifstream in(p.risk_config_path);
        if (in) {
            json j;
            in >> j;
            r = risk_limits_from_json(j);
        }
    }
    return r;
}

void Simulator::Impl::init() {
    if (p.strategy_config_path.empty())
        throw std::runtime_error("strategy_config_path required");

    json sc;
    {
        std::ifstream in(p.strategy_config_path);
        if (!in) throw std::runtime_error("cannot open strategy config " + p.strategy_config_path);
        in >> sc;
    }
    const StrategyConfig scfg = StrategyConfig::from_json(sc);

    if (p.charges_path.empty()) throw std::runtime_error("charges_path required");
    json cj;
    {
        std::ifstream in(p.charges_path);
        if (!in) throw std::runtime_error("cannot open charge config " + p.charges_path);
        in >> cj;
    }
    cost_model = std::make_unique<IndiaCostModel>(ChargeConfig::from_json(cj));
    // The gate must point at the stable cost model (TradeGate holds a pointer).
    gate = TradeGate(*cost_model, p.tax_rate);

    latency = std::make_unique<LatencyModel>(p.latency_base_us, p.latency_jitter_us,
                                             p.seed, p.latency_drop_probability);
    matching = std::make_unique<MatchingEngine>(p.participation);
    risk = RiskEngine(make_risk_limits(p), p.initial_capital_paise);
    risk.arm_kill_file("/tmp/arth/kill");

    broker = std::make_unique<SimBroker>(this);
    sink = std::make_unique<FillSink>(this);
    oms = std::make_unique<OrderManager>(*broker, *sink, 2);

    strategy = make_strategy(scfg);
    if (!strategy) {
        throw std::runtime_error("unknown strategy class " + scfg.clazz);
    }

    feed = std::make_unique<MarketDataFeed>();
    // Realized net per round trip feeds the risk engine's daily-loss guard.
    ledger = std::make_unique<RoundTripLedger>(
        p.tax_rate, [this](const Fill& f, Money realized) { risk.on_fill(f, realized); });
    gateway = std::make_unique<TradeGateway>(risk, portfolio, *oms, *feed, gate,
                                             p.risk_buffer_paise, p.initial_capital_paise);
}

void Simulator::Impl::on_order_update(const Order& o) {
    orders_json_.push_back(to_json(o));
}

void Simulator::Impl::account_fill(const Fill& f, Money ref_mid) {
    // Backfill the strategy name (resting fills arrive with an empty tag).
    Fill resolved = f;
    if (resolved.strategy.empty() && oms) {
        const Order* o = oms->find(f.order_id);
        if (o) resolved.strategy = o->strategy;
    }
    // Keep the OMS's stored order status / filled quantity accurate.
    if (oms) oms->on_fill(resolved);

    Trade t;
    t.order_id = resolved.order_id;
    t.symbol = resolved.symbol;
    t.strategy = resolved.strategy;
    t.side = resolved.side;
    t.quantity = resolved.quantity;
    t.price_paise = resolved.price_paise;
    t.turnover_paise = mul_money(resolved.quantity, resolved.price_paise);
    t.timestamp_us = resolved.timestamp_us;

    const CostBreakdown cost = cost_model->calculate(t);
    const Money slip = mul_money(resolved.quantity,
                                 std::llabs(resolved.price_paise - ref_mid));

    slip_total += slip;

    portfolio.apply_fill(resolved);
    if (strategy) strategy->onFill(resolved);
    report_.orders_filled++;

    // Per-fill accounting record: answer to "why did this become that".
    json rec = to_json(resolved);
    rec["reference_mid"] = to_rupees(ref_mid);
    rec["slippage"] = to_rupees(slip);
    rec["costs"] = to_json(cost);
    fills_json_.push_back(std::move(rec));

    // Round-trip attribution + totals (gross/cost/tax/daily) live in the ledger.
    ledger->record_fill(resolved, cost);
}

void Simulator::Impl::close_open_positions(bool* placed_any) {
    *placed_any = false;
    const auto syms = portfolio.snapshot();
    for (const auto& [sym, pos] : syms) {
        if (pos.quantity == 0) continue;
        auto bit = books.find(sym);
        if (bit == books.end()) continue;
        Order o;
        o.symbol = sym;
        o.strategy = "EOD_FLATTEN";
        o.side = pos.quantity > 0 ? Side::SELL : Side::BUY;
        o.type = OrderType::MARKET;
        o.quantity = std::llabs(pos.quantity);
        o.requested_at_us = bit->second.timestamp_us;
        oms->submit(o);
        *placed_any = true;
    }
}

void Simulator::Impl::run_all() {
    const auto events = MarketDataLoader::load(p.market_data_path);

    int64_t first_ts = 0;
    bool got_any = false;
    for (const auto& mev : events) {
        const int64_t ts = mev.snapshot.timestamp_us;
        if (!got_any) { first_ts = ts; got_any = true; }
        report_.period_end_us = ts;
        auto shared = std::make_shared<MarketEvent>(mev);
        Ev e;
        e.t = ts;
        e.seq = seqctr++;
        e.kind = EvKind::MARKET;
        e.mev = std::move(shared);
        pq.push(e);
    }
    report_.period_start_us = first_ts;

    bool flattened = false;
    for (;;) {
        while (!pq.empty()) {
            Ev e = pq.top();
            pq.pop();
            switch (e.kind) {
                case EvKind::MARKET: {
                    const auto& mev = *e.mev;
                    const std::string& sym = mev.snapshot.symbol;
                    books[sym] = mev.snapshot;
                    portfolio.set_last_price(sym, mev.snapshot.mid());
                    if (feed) feed->update(sym, mev.snapshot);
                    matching->process_market_event(mev, [&](const Fill& f) {
                        account_fill(f, mev.snapshot.mid());
                    });
                    if (strategy) strategy->onMarketEvent(mev, *gateway);
                    break;
                }
                case EvKind::ACTIVATE: {
                    const Order* o = oms->find(e.oid);
                    if (!o || !o->is_active()) break;
                    const auto bit = books.find(o->symbol);
                    if (bit == books.end()) break;
                    const Money ref_mid = bit->second.mid();
                    matching->attempt_aggressive(*o, bit->second, e.t, [&](const Fill& f) {
                        account_fill(f, ref_mid);
                    });
                    break;
                }
                case EvKind::CANCEL: {
                    const Order* o = oms->find(e.oid);
                    if (o) matching->cancel(*o);
                    break;
                }
            }
            if (risk.killed()) break;
        }
        if (risk.killed()) { report_.kill_switch_tripped = 1; break; }
        if (!flattened && p.flatten_at_end) {
            bool any = false;
            close_open_positions(&any);
            flattened = true;
            if (!any) break;
        } else {
            break;
        }
    }

    finalize_report();
}

void Simulator::Impl::finalize_report() {
    report_.gross_pnl_paise = ledger->gross_pnl_paise();
    report_.costs = ledger->costs();
    report_.measured_slippage_paise = slip_total;
    report_.net_pnl_paise = report_.gross_pnl_paise - report_.costs.total_paise();
    report_.tax_provision_paise = ledger->tax_provision_paise();
    report_.net_after_tax_paise = report_.net_pnl_paise - report_.tax_provision_paise;
    report_.orders_submitted = oms ? oms->last_id() : 0;
    report_.trades = static_cast<int>(ledger->trades().size());

    // Per-day series for risk metrics.
    std::vector<double> day_nets;
    for (const auto& [d, v] : ledger->daily_net()) day_nets.push_back(static_cast<double>(v));
    if (!day_nets.empty()) {
        double sum = 0;
        for (double v : day_nets) sum += v;
        const double mean = sum / day_nets.size();
        double var = 0;
        for (double v : day_nets) var += (v - mean) * (v - mean);
        var /= day_nets.size();
        const double sd = std::sqrt(var);
        double down = 0;
        int dn = 0;
        for (double v : day_nets) if (v < mean) { down += (mean - v) * (mean - v); ++dn; }
        const double down_sd = dn ? std::sqrt(down / dn) : 0.0;
        if (sd > 0) report_.sharpe = mean / sd * std::sqrt(252.0);
        if (down_sd > 0) report_.sortino = mean / down_sd * std::sqrt(252.0);
    }

    // Max drawdown from the cumulative equity curve.
    double curve = static_cast<double>(p.initial_capital_paise);
    double peak = curve;
    double mdd = 0;
    for (double v : day_nets) {
        curve += v;
        peak = std::max(peak, curve);
        if (peak > 0) mdd = std::max(mdd, (peak - curve) / peak * 100.0);
    }
    report_.max_drawdown_pct = mdd;

    const double years = report_.period_end_us - report_.period_start_us > 0
        ? (report_.period_end_us - report_.period_start_us) / 3.154e13 : 1.0;
    const double end_equity = static_cast<double>(p.initial_capital_paise) + curve;
    if (years > 0 && p.initial_capital_paise > 0 && end_equity > 0) {
        const double r = std::pow(end_equity / static_cast<double>(p.initial_capital_paise),
                                  1.0 / years) - 1.0;
        report_.cagr_pct = r * 100.0;
    }

    int wins = 0, losses = 0;
    Money gw = 0, gl = 0;
    Money ag = 0, ac = 0, an = 0;
    for (const auto& t : ledger->trades()) {
        // Read the exact integer-paise figures (no double round-trip).
        Money g = t.value("gross_paise", static_cast<Money>(0));
        Money n = t.value("net_paise", static_cast<Money>(0));
        Money c = t.value("costs_total_paise", static_cast<Money>(0));
        ag += g; ac += c; an += n;
        if (g > 0) { ++wins; gw += g; } else if (g < 0) { ++losses; gl += -g; }
    }
    report_.winners = wins;
    report_.losers = losses;
    if (report_.trades) {
        report_.win_rate = static_cast<double>(wins) / report_.trades;
        report_.avg_trade_gross_paise = ag / report_.trades;
        report_.avg_trade_costs_paise = ac / report_.trades;
        report_.avg_trade_net_paise = an / report_.trades;
    }
    report_.profit_factor = gl > 0 ? gw / gl : (gw > 0 ? 1e9 : 0.0);

    double best = 0, worst = 0;
    for (const auto& [d, v] : ledger->daily_net()) {
        best = std::max(best, static_cast<double>(v));
        worst = std::min(worst, static_cast<double>(v));
    }
    report_.best_day_paise = static_cast<Money>(best);
    report_.worst_day_paise = static_cast<Money>(worst);

    report_.rejected_orders = risk.rejected_count();
    decide_verdict();
}

void Simulator::Impl::decide_verdict() {
    auto d = VerdictDecider::decide(report_.trades, report_.net_after_tax_paise,
                                    report_.profit_factor, report_.sharpe,
                                    report_.max_drawdown_pct);
    report_.verdict = std::move(d.verdict);
    report_.verdict_reasons = std::move(d.reasons);
}

json BacktestReport::summary() const {
    return {
        {"period_start", unix_to_iso8601(period_start_us)},
        {"period_end", unix_to_iso8601(period_end_us)},
        {"gross_pnl", to_rupees(gross_pnl_paise)},
        {"costs", to_json(costs)},
        {"slippage", to_rupees(measured_slippage_paise)},
        {"net_pnl", to_rupees(net_pnl_paise)},
        {"tax_provision", to_rupees(tax_provision_paise)},
        {"net_after_tax", to_rupees(net_after_tax_paise)},
        {"orders_submitted", orders_submitted},
        {"orders_filled", orders_filled},
        {"trades", trades},
        {"winners", winners},
        {"losers", losers},
        {"win_rate", win_rate},
        {"profit_factor", profit_factor},
        {"sharpe", sharpe},
        {"sortino", sortino},
        {"max_drawdown_pct", max_drawdown_pct},
        {"cagr_pct", cagr_pct},
        {"avg_trade_gross", to_rupees(avg_trade_gross_paise)},
        {"avg_trade_costs", to_rupees(avg_trade_costs_paise)},
        {"avg_trade_net", to_rupees(avg_trade_net_paise)},
        {"best_day", to_rupees(best_day_paise)},
        {"worst_day", to_rupees(worst_day_paise)},
        {"rejected_orders", rejected_orders},
        {"kill_switch_tripped", kill_switch_tripped},
        {"verdict", verdict},
        {"verdict_reasons", verdict_reasons}
    };
}

Simulator::Simulator(BacktestParams params)
    : impl_(std::make_unique<Impl>(std::move(params))) {}

Simulator::~Simulator() = default;

BacktestReport Simulator::run() {
    impl_->init();
    impl_->run_all();
    return impl_->report_;
}

const std::vector<json>& Simulator::fills_log() const { return impl_->fills(); }
const std::vector<json>& Simulator::orders_log() const { return impl_->orders(); }
const std::vector<json>& Simulator::trades_log() const { return impl_->trades(); }

}  // namespace arth