# ARTH Roadmap

A living, prioritized view of where ARTH goes next. The three pillars stay
constant across every milestone:

1. **The cost gate remains absolute.** Any live-money path must keep refusing
   trades that do not clear friction.
2. **Money stays integer paise.** No float ever enters accounting.
3. **Every risk stop is independent.** Kill switch, hard limits, and the
   feed guard must keep working without strategy cooperation.

Unreleased work in the [CHANGELOG](../CHANGELOG.md) also mirrors this list.

---

## How to read this document

- **[Short term]** — close existing seams; done on `master` behind the
  current abstraction boundaries.
- **[Medium term]** — research → execution maturity; each item is a
  milestone with its own acceptance criteria.
- **[Long term]** — scale, compliance, and distribution.
- **[Non-goals]** — things ARTH explicitly will not try to be.

Items are not written in stone; the repository owner reprioritizes as the
market, regulations, and learnings change.

---

## Short term — close the existing seams

### Live broker connectivity
`IBroker` documents "sim, paper, live" but only `SimBroker` (C++) and a
Python `MockBroker` exist. Implement a real venue adapter (e.g. Zerodha Kite
Connect, Upstox, Dhan) behind the existing interface:

- order placement / ack / cancel with the retry-on-transient guarantee
  preserved by `OrderManager`
- streaming fills through `IOrderSink::on_fill` (no new callback paths)
- reconnect + session lifecycle, clock/shape mapped to the engine's
  `*_us` conventions
- sandbox-first: broker sandbox credentials, zero real money

**Acceptance:** a new `Broker*` class, `IBroker` unchanged, tests with a
recorded venue session, and the paper tier still green.

### Live market-data feed
`MarketDataFeed` is the narrow interface execution already depends on. Add a
real-time adapter (tick/WebSocket to snapshot + `MarketStateSnapshot`) so the
market guard's stale-data / tick-jump / volatility checks run against live
quotes instead of replayed NDJSON.

**Acceptance:** `MarketDataFeed::update` fed by a live stream with no change
to strategies or the gateway; guard verdicts honoured in real time.

### Persist engine output to the accounting DB
The Postgres schema (`orders`, `fills`, `trade_costs`, `positions`,
`ledger`, `round_trips`) and its views/indexes already describe the audit
trail the engine produces. Wire the simulator and paper engine to persist
their output instead of only emitting JSON reports.

**Acceptance:** a full backtest session lands in Postgres; `v_platform_pnl`
matches the session summary net-after-tax to the paise.

### Paper-tier parity and parameter research
The paper tier must stay a faithful mirror of engine economics. Then revive
research automation:

- walk-forward + hyperparameter sweeps driving the backtest CLI
  (the `param_search` experiment was removed as dead code — rebuild it on
  today's components)
- per-strategy parameter grids reported with the same REJECT/APPROVE verdict

### Dashboard hardening (local-first)
Before any networked use:

- authentication + TLS on the WS/REST server (SECURITY.md already requires
  this for non-local exposure)
- kill-switch and daily-loss-limit alerts surfaced to the operator

---

## Medium term — research → execution maturity

### Strategy breadth (OCP registry)
More strategies under `StrategyRegistry` — no dispatcher edits:

- pairs / statistical arbitrage and spread mean reversion
- grid / intraday mean-variance portfolios
- order-book microstructure signals on level-2 data
- portfolio-level capital allocation *across* strategies (per-strategy risk
  budgets feeding `RiskEngine`)

**Acceptance:** each new strategy ships with `onMarketEvent`/`onFill`
behaviour tests and a backtest verdict, matching the momentum /
mean-reversion / imbalance pattern.

### Slippage and microstructure fidelity
Better impact-cost modeling on the feed side:

- volume-aware participation (book-depth based, not fixed slippage)
- trade-print and auction/opening-print handling
- market-impact curves per symbol measured from the paper tier

### Margin awareness for non-equity classes
Charge models for `futures` and `options` already exist in config. Add:
- SPAN-style intraday margin checks for futures/options exposure
- premium-decay / greeks-aware proposal grading for options strategies

**Acceptance:** futures/options strategies cannot exceed margin with the same
hard-limit guarantee equities have.

### Operational observability
- structured logs + metrics (order latency, gate margin_ratio distributions,
  rejection reasons) exported to the dashboard
- a runbook: start/stop, kill switch, feed loss, DB recovery

---

## Long term — scale & compliance

### SEBI algo-trading compliance
The immutable account ledger is a natural fit for a RegCAP-style audit trail.
Future work includes:

- broker algo-trading policy compliance (order-log retention, client code
  tagging, kill-switch certification)
- T+1 settlement / delivery-cycle handling for `equity_delivery`
- disclaimers, documented risk parameters for distribution

### Distribution architecture
- container orchestration (the Docker image + compose exist as seeds)
- multi-session / multi-strategy portfolio runs with shared risk state
- deployment of the dashboard as a managed (authenticated) service

### Continuous validation
- scheduled nightly backtests re-running on fresh data, verdicts appended to
  the DB (`round_trips` + `v_roundtrip_quality`)
- fuzz + property tests on money arithmetic and the trade gate with every
  release

---

## Non-goals

ARTH will not become:

- **A broker.** It connects to venues and brokers; it does not custody money
  or clear trades.
- **A retail "copy-trading" product.** The gate rejects most noise; signal
  quality stays the point.
- **A float-based analytics engine.** Analytical dashboards may display
  rupees, but accounting paths remain integer paise.
- **A general backtesting SaaS.** The reference working model is a focused,
  self-hostable platform for intraday Indian markets.

---

## Tracking

Progress lands in:

- `CHANGELOG.md` — released items (Keep a Changelog)
- `docs/ARCHITECTURE.md` — invariants that new features must preserve
- `CONTRIBUTING.md` — how to pick up an item and get it reviewed

Suggestions and corrections belong in a GitHub issue (see
[CONTRIBUTING](../CONTRIBUTING.md)).