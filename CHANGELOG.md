# Changelog

All notable changes to this project are documented here. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- `arth livefeed start|stop|status`: unofficial NSE/BSE live-quote tap that
  normalizes real market quotes into the paper tier's NDJSON contract
  (`ts/sym/b/a/p/pq`, integer paise, deduped, poll-throttled). Sources and the
  BSE scripcode map live in `config/feeds/live.json`; BSE verified live end to
  end (RELIANCE 1284.40, TCS 2344.00); NSE uses the community
  `/api/quote-equity` session bootstrap and needs Indian egress. New
  `python/datafeed/` package plus offline tests (`python/tests/test_datafeed.py`,
  7 tests).
- `arth` command-line facade (`bin/arth`) covering all platform use cases:
  `build`, `test`, `doctor`, `data generate|info`, `research`, `backtest`,
  `paper start|stop|status`, `dash start|stop|status`, `kill`, `db
  up|init|psql|status|down`, `backup`, `config list|show|validate`, `demo`,
  `version`. Zero new dependencies (Python stdlib); documented in
  `docs/CLI.md`.
- `config validate` performs structural checks (strategy class registered in
  the C++ registry, charge fields finite/non-negative, risk shape).
- C++ test runner accepts `-t <pattern>` to run a subset of tests.
- CLI smoke tests: `python/tests/test_cli.py` (11 tests).

### Changed
- `scripts/*.sh` are now thin shims delegating to `arth` (behavior preserved,
  back-compat maintained).

### Fixed
- Nothing yet.

## [0.4.0] — 2026-08-28

Refactor across all tiers: dead code removal, SOLID layering, and infra
hardening. No public behavior changed — all tiers verified green
(C++ `4113 checks, 0 failures`; pytest `16 passed`; `tsc --noEmit` clean).

### Removed
- C++ dead APIs: `TradeEngine::on_fill`, `RiskEngine::note_order_rejected`,
  `Portfolio`-adjacent `ledger.hpp`, `TradeGate::approved_with_margin`,
  `Pnl::attributable_costs_paise`, `MatchingEngine` write-only last-price
  tracking, and unused market helpers (`microprice`, top-of-book `imbalance`,
  `print_event`).
- Python dead modules: `python/api/paper.py`, unused
  `research/optimization/param_search.py`, unused imports in `broker.py`,
  `metrics.py`, and `run_research.py`.
- TypeScript unused `Order` / `OrderStatus` types and the repo's empty dirs
  and stale live snapshot.

### Changed
- **OCP** — strategies self-register via a new `StrategyRegistry`; adding a
  strategy no longer edits the central dispatcher.
- **DRY/LSP** — position/entry bookkeeping extracted into a shared
  `PositionTracker` used by all three strategies.
- **DIP** — `RiskEngine` now depends on the injected `IMarketGuard`
  abstraction instead of a hard-coded `MarketGuard` (with default + mock
  coverage).
- **ISP** — the never-used `FillCallback` is stripped from `IBroker::place`
  and `OrderManager::submit` (fills flow through `IOrderSink`).
- Python paper tier split into `api/paper_engine.py`, `paper_ledger.py`, and
  `paper_strategy.py` (composition root only in `run_paper.py`).

### Fixed
- `docker/Dockerfile` `COPY` of a nonexistent repo-root `Makefile` (would fail
  the image build).
- `cpp/Makefile clean` left stale `.d` dependency artifacts (`*.d` now also
  ignored by git).
- `scripts/emergency-kill.sh` now trips the on-disk engine kill switch
  (`/tmp/arth/kill`) before killing processes.
- Postgres schema missing indexes for FIFO attribution (`fills(symbol,ts)`),
  ledger audit trails, and time/strategy-bucketed P&L.

## [0.3.0] — 2026-08-28

Correctness hardening of cost/risk/accounting (the “Phase 1” bug-fix pass).
Regression tests added for every fix.

### Fixed
- **Stale-feed baseline** — market state’s reference timestamp advanced on
  every quote, not pinned to the session’s first tick.
- **Trade gate double-count** — spread crossing is now a single `slippage_paise`
  cost on the mid projection; gross is not double-charged.
- **Order duplication on rejection** — `OrderManager` only retries transient
  venue conditions (`timeout`, `reconnect`, `rate_limit`); a final rejection
  is never re-sent (`Attempt::ACCEPTED / RETRYABLE / REJECTED`).
- **Unenforced limits** — `max_symbol_exposure_paise` and
  `max_orders_per_second` were parsed but never enforced; both now gate orders.
- **Money-free accounting in Python** — `PaperLedger` partial-sell/short
  accounting rewritten to mirror `Portfolio::apply_fill` (signed positions,
  weighted averages, FOK shorts, flat-book cleanup).
- **Float→money boundary** — `finalize_report` now reads suffixed `*_paise`
  int fields instead of reconstructing money from rupees doubles.
- **Momentum deadlock** — warm-up floor changed from `max(lookback,10)` to
  `lookback`; `lookback < 2` returns early (short lookbacks no longer stall).
- **Saturated multiply** — `mul_money` clamps instead of silently wrapping on
  int64 overflow.

### Changed
- Risk limits and the market guard are now fully loadable from JSON config
  (`config/risk/risk.json`).

## [0.2.0] — 2026-08-28

Operational tooling and the accounting ledger.

### Added
- `scripts/` ops suite: `build`, `test`, `gen-data`, `backtest`,
  `paper-trade`, `emergency-kill`, `backup`.
- PostgreSQL accounting schema + seed (`sql/schema.sql`, `sql/seed.sql`):
  `orders`, `fills`, `trade_costs`, `positions`, `ledger`, `round_trips`,
  `v_roundtrip_quality`, `v_platform_pnl` — all money in integer paise.
- `docker/` — docker-compose Postgres service and a platform Docker image
  (C++ engine + Python tier).
- `run_demo.sh` — end-to-end demo (research → backtest → verdict).

## [0.1.0] — 2026-08-28

Initial platform release.

### Added
- **C++17 low-latency engine**: Indian-market cost model (brokerage, STT,
  exchange fee, SEBI fee, stamp duty, GST, slippage; effective 2026-04-01),
  integer-paise accounting (PnL, portfolio, round-trip ledger), the
  cost-aware trade gate, hard risk limits, feed-quality market guard,
  momentum / mean-reversion / order-book-imbalance strategies, `OrderManager`
  + `IBroker` execution abstraction, latency model, matching engine,
  event-driven backtest simulator, CLI tools (`backtest`,
  `gen-market-data`), and a full unit + property test suite.
- **Python research tier**: cost-aware metrics (Sharpe, Sortino, drawdown,
  profit factor, trade-edge CI), walk-forward splits, per-symbol verdicts.
- **TypeScript dashboard**: WebSocket (`:8787`) + REST (`:8788`) server and a
  control-center UI.