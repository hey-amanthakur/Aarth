<div align="center">

# ARTH

**Cost-Aware, Low-Latency Algorithmic Trading for Indian Markets**

A from-scratch, three-tier trading platform whose core rule is simple: **never
trade unless the expected edge clears every cost** — brokerage, STT, exchange
fees, SEBI charges, stamp duty, GST, slippage, and tax.

`ExpectedEdge − costs − slippage − taxes > risk_buffer` → **TRADE** ·
otherwise → **NO TRADE (REJECT)**

> A strategy that returns `REJECT` is a *successful* platform outcome: it
> refused to lose money to fees and slippage.

| Tier       | Language      | Role                                              |
|------------|---------------|---------------------------------------------------|
| `cpp/`     | C++17         | Low-latency engine: cost model, accounting, risk, strategies, backtesting |
| `python/`  | Python 3      | Research & validation, metrics, paper trading     |
| `typescript/` | TypeScript | Live operations dashboard (WS + REST)           |
| `sql/`     | PostgreSQL    | Auditable accounting ledger                       |

</div>

---

## Table of contents

- [Why ARTH](#why-arth)
- [Core principles](#core-principles)
- [Architecture at a glance](#architecture-at-a-glance)
- [Features](#features)
- [Repository layout](#repository-layout)
- [Stack](#stack)
- [Quickstart](#quickstart)
- [Usage](#usage)
  - [Build & test the C++ core](#build--test-the-c-core)
  - [Generate a market feed](#generate-a-market-feed)
  - [Research: edge vs cost](#research-edge-vs-cost)
  - [Cost-aware backtest](#cost-aware-backtest)
  - [Paper trading & dashboard](#paper-trading--dashboard)
  - [Live market feed](#live-market-feed)
  - [Accounting database](#accounting-database-postgresql)
- [Operations scripts](#operations-scripts)
- [Configuration](#configuration)
- [Testing](#testing)
- [Documentation](#documentation)
- [Development](#development)
- [License](#license)

---

## Why ARTH

Most backtests report *gross* P&L and quietly ignore the friction that makes
intraday equity strategies unprofitable in India: STT, exchange transaction
charges, SEBI fees, stamp duty, GST, brokerage, and — most importantly —
slippage on the way in *and* out.

ARTH treats **costs as first-class citizens**. Every proposed trade is
projected, run through a full cost model, and compared against its *expected
exit*. If the edge is smaller than the friction (plus a configurable risk
buffer), the platform refuses to trade. Refusing is a feature, not a bug.

## Core principles

| Principle | Rule |
|---|---|
| **Cost-aware edge gate** | No order is submitted unless `expected edge > total round-trip friction + risk buffer` |
| **Integer money** | All monetary values are **int64 paise** (₹0.01 = 1 paise). Floats never enter accounting; conversions go through `llround`. |
| **Independent kill switch** | A process-level *and* file-based (`/tmp/arth/kill`) emergency switch stops new orders instantly. |
| **Hard risk limits** | Position, exposure, notional, order-rate, and daily-loss caps are enforced before any order reaches a venue. |
| **Feed-quality guard** | Stale data, absurd tick jumps, and intraday volatility breaches block trading on that symbol. |
| **Dependency inversion** | Accounting, market-data guard, and execution venues are abstractions (`IPortfolio`, `IMarketGuard`, `IBroker`) so they can be swapped or faked in tests. |
| **Open/closed strategy layer** | Strategies self-register in a factory registry — adding one never touches the dispatcher. |

## Architecture at a glance

```
 market feed (NDJSON)                       ┌─────────────── SQL / Postgres (Docker) ──┐
        │                                   │ orders · fills · trade_costs · positions │
        ▼                                   │ ledger · round_trips · views             │
┌───────────────┐   quote  ┌──────────────┐ └──────────────────────────────────────────┘
│ MarketDataFeed│────────► │ Strategy      │
└───────────────┘          │ (registry)    │
        ▲                  └──────┬────────┘
        │ books + prints         │ projected exit + order
        │                        ▼
┌───────────────┐         ┌───────────────┐        ┌───────────────────┐
│ MatchingEngine│◄────────│ TradeGateway  │───────►│ RiskEngine        │
│ (sim venue)   │  fills  │  (IExecution) │  pre-  │ feed guard        │
└───────────────┘         │   trade gate  │  trade │ hard limits       │
        ▲                  │   risk engine│  checks│ kill switch       │
        │                  └──────┬────────┘        └───────────────────┘
        │                         │ OrderManager (OMS): retries, status
        │                         ▼
        │                  ┌───────────────┐      ┌────────────────────┐
        │                  │  IBroker      │      │ Portfolio/IPortfolio│
        └── fill back ►───┘  (venue)       │◄─────│ RoundTripLedger    │
                             └─────────────┘      │ CostBreakdown      │
                                                  └────────────────────┘
```

The paper tier mirrors the C++ economics in Python and writes a snapshot that
the TypeScript dashboard streams live over WebSocket.

## Features

- **Full India cost model** per instrument class (`equity_intraday`,
  `equity_delivery`, `futures`, `options`) — brokerage, STT, exchange
  transaction fee, SEBI fee (₹10/crore), stamp duty, GST, and configurable
  slippage, effective 2026-04-01.
- **Cost-aware trade gate** that provisions tax on the exact (unrounded) net
  and refuses trades that do not clear friction.
- **Integer-money accounting**: FIFO round-trip attribution, weighted-average
  positions, per-component cost breakdowns, net after tax.
- **Risk engine**: daily-loss cap, max positions, per-symbol position/exposure,
  order notional, orders-per-second throttle, drawdown guard, and a stale-feed /
  tick-jump / volatility **market guard** — all independently tested.
- **Resilient order management**: transient venue errors (`timeout`,
  `reconnect`, `rate_limit`) retried up to a bound; *final rejections are never
  re-sent* (fixes the order-duplication bug class).
- **Three strategies** with shared position tracking and a self-registering
  factory: momentum trend-following, z-score mean reversion, and order-book
  imbalance.
- **Event-driven backtest simulator** with latency model, matching engine,
  partial fills, EOD flatten, and a REJECT/APPROVE verdict per run.
- **Python research tier**: cost-aware metrics (Sharpe, Sortino, drawdown,
  profit factor, trade-edge CI), walk-forward splits, and a per-symbol verdict.
- **Paper trading + live dashboard**: replay a feed, track positions and
  round-trips, and stream the state to a control center UI.
- **Live market feed**: `arth livefeed` polls unofficial NSE/BSE quote
  endpoints (no broker keys) and normalizes them into the platform NDJSON
  contract, so the paper tier can run on real market data — verified live on
  BSE, and via the community NSE API for Indian egress.
- **Auditable accounting DB**: Postgres schema with indexes on FIFO
  attribution, per-order/per-fill ledger trails, and time-bucketed P&L.

## Repository layout

```
cpp/            C++17 engine — cost model, accounting (pnl/portfolio/ledger),
                trade gate, risk, strategies, matching engine, event-driven
                simulator, CLI tools + market-data generator, and the test
                suite (cpp/tools, cpp/tests)
python/         Research & ops — cost-model mirror, metrics, paper engine,
                paper ledger/strategy, dashboard snapshot writer, live feed
                (datafeed/: NSE/BSE quote tap -> NDJSON)
typescript/     Dashboard — WebSocket (:8787) + REST (:8788) server and UI
bin/            `arth` — the platform command-line facade (build / test / data /
                research / backtest / paper / livefeed / dash / db / ...)
config/         YAML (human spec) + JSON (machine) — charges, strategies, risk,
                live feed sources
sql/            PostgreSQL accounting schema + seed (audit trail)
scripts/        thin shims delegating to `arth` (build / test / backtest /
                paper-trade / emergency-kill / backup / gen-data)
docker/         Postgres accounting DB (docker-compose) + platform image
data/           raw feeds, backtest artifacts, live paper snapshot, live feed
docs/           architecture and deep-dive documentation
```

## Stack

- **C++17 (clang++)** — low-latency core, compiled with a plain `Makefile`;
  vendored `nlohmann/json` (no external build system or network required).
- **Python 3** — research/validation/paper tier (`python/.venv`, numpy/pandas).
- **TypeScript/Node** — dashboard (WebSocket + REST, `ws`).
- **PostgreSQL 16** — accounting ledger via Docker.

---

## Quickstart

```bash
# 1. Build and verify the full platform (C++ core, Python, TypeScript)
./bin/arth build
./bin/arth test                # C++ 4113 checks / 0 failures + Python tests + tsc

# 2. Generate a synthetic market feed
./bin/arth data generate --ticks 3000 --days 3 --seed 7 --out data/raw/market.ndjson

# 3. Research: does the edge clear costs?
./bin/arth research --data data/raw/market.ndjson

# 4. Cost-aware backtest
./bin/arth backtest --data data/raw/market.ndjson

# 5. Paper trade + live dashboard
./bin/arth paper start --daemon   # open http://localhost:8788/

# 6. Optional — run the paper tier on real quotes
./bin/arth livefeed start --exchanges BSE --symbols TCS,RELIANCE --check
```

---

## Usage

### Build & test the C++ core

```bash
scripts/build.sh        # compile engine + tools + tests into cpp/bin
scripts/test.sh         # run all 4113 unit + property checks
```

Everything passes: cost model, PnL, portfolio, round-trip ledger, trade gate,
risk engine, strategies, broker/OMS/gateway, latency, matching engine, and the
simulator. Add a regression test with every bug fix (see
[CONTRIBUTING.md](CONTRIBUTING.md)).

### Generate a market feed

```bash
scripts/gen-data.sh data/raw/market.ndjson
```

Compact NDJSON, one line per quote/print:

```
{"ts":1000,"sym":"A","b":[[999,10]],"a":[[1001,10]],"p":1000,"pq":5}
```

- `ts` — engine-microsecond timestamp
- `b` / `a` — up to 5 bid/ask price/qty levels stepping away from best
- `p` / `pq` — optional last trade print and quantity

### Research: edge vs cost

```bash
python/.venv/bin/python python/research/run_research.py \
  --data data/raw/market.ndjson \
  --charges config/charges/india/2026-04-01/equity_intraday.json \
  --symbols RELIANCE HDFCBANK TCS INFY
```

Produces a per-symbol, **cost-aware** report: gross/net P&L, Sharpe, Sortino,
max drawdown, profit factor, costs, a confidence interval on the net trade
edge, and a **REJECT / APPROVE** verdict — a strategy must clear costs to be
approved.

### Cost-aware backtest

```bash
scripts/backtest.sh
# or directly:
cpp/bin/backtest \
  --data data/raw/market.ndjson \
  --strategy config/strategies/momentum_v3.json \
  --charges config/charges/india/2026-04-01/equity_intraday.json \
  --risk config/risk/risk.json \
  --out data/backtests/my_run
```

Emits `session.{summary,orders,fills,trades}` — gross, per-component costs,
net-after-tax, and a **REJECT / APPROVE** verdict. **REJECT → exit code 2** (a
valid, expected outcome, not an error).

> **Note:** strategy and risk configs ship in both `.yaml` (human spec) and
> `.json`. The C++ engine parses **JSON**; YAML is the Python/research spec.

### Paper trading & dashboard

```bash
scripts/paper-trade.sh   # paper engine -> data/live/snapshot.json -> dashboard
```

- **Paper engine** — `python/api/run_paper.py` replays a feed (synthetic or the
  live feed below) through the cost model, tracks positions and round-trips,
  and writes the live snapshot.
- **Dashboard server** — WebSocket on `:8787`, REST on `:8788`. Open
  `http://localhost:8788/` for the control center: capital, exposure, P&L
  (gross / costs / net-after-tax), risk stats, equity curve, strategies,
  positions, recent fills, and round-trips.

### Live market feed

Unofficial NSE/BSE quote tap (no broker keys, no exchange websocket feeds):

```bash
./bin/arth livefeed start --exchanges BSE --symbols TCS,RELIANCE --check   # one live poll
./bin/arth livefeed start --exchanges NSE,BSE --daemon                      # stream -> data/live/feed.ndjson
./bin/arth paper start --data data/live/feed.ndjson                         # paper engine on real quotes
```

Every quote is normalized into the platform NDJSON contract
(`ts` / `sym` / `b` / `a` / `p` / `pq`, integer paise) and deduped, so the
paper tier and dashboard treat it exactly like a synthetic feed. BSE exposes
LTP/OHLC only — the tap emits a synthetic mid-book at the print so the engine's
price fallback stays well-defined. Sources and the BSE scripcode map live in
`config/feeds/live.json`.

> **Network note:** the BSE endpoint is verified reachable from non-India
> networks; NSE (`api.nseindia.com`/`www.nseindia.com`) blocks foreign egress
> and normally requires running from India or a VPN.

### Accounting database (PostgreSQL)

```bash
docker compose -f docker/docker-compose.yml up -d db
docker compose -f docker/docker-compose.yml exec -T db psql -U arth -d arth < sql/schema.sql
docker compose -f docker/docker-compose.yml exec -T db psql -U arth -d arth < sql/seed.sql
```

Tables: `orders`, `fills`, `trade_costs`, `positions`, `ledger`, `round_trips`,
plus the `v_roundtrip_quality` and `v_platform_pnl` views. All money is integer
paise. The seed demonstrates a round trip whose gross **+₹300** is wiped by
**₹294** of costs → net **−₹44.40** — exactly the trade the platform rejects.

## Operations scripts

| Script                      | Purpose                                        |
|-----------------------------|------------------------------------------------|
| `scripts/build.sh`          | compile the C++ core + tools + tests           |
| `scripts/test.sh`           | run the full C++ test suite                    |
| `scripts/gen-data.sh`       | generate a synthetic market feed               |
| `scripts/backtest.sh`       | run a cost-aware backtest                      |
| `scripts/paper-trade.sh`    | paper engine + dashboard                       |
| `scripts/emergency-kill.sh` | trip the kill switch and stop all Arth processes |
| `scripts/backup.sh`         | tar config / sql / scripts / docs / sources    |
| `run_demo.sh`               | end-to-end demo: research → backtest → verdict |

> **Emergency stop:** `scripts/emergency-kill.sh` first writes
> `/tmp/arth/kill`, which the risk engine polls before approving any order, so
> a running engine refuses new business *before* processes are killed.

> **Arth vs scripts:** `bin/arth` is the primary entry point — every script
> above is a thin shim that delegates to it (`arth build`, `arth paper`,
> `arth livefeed`, `arth db`, …). Scripts are kept for back-compatibility.

## Configuration

| Path | Contents |
|------|----------|
| `config/charges/india/2026-04-01/*.json` | brokerage, STT, exchange fee, **SEBI fee (₹10/crore = 1000 paise/crore)**, stamp duty, GST, slippage — per instrument class |
| `config/strategies/*.{yaml,json}` | `momentum_v3`, `mean_reversion_v1`, `orderbook_imbalance_v1` with params |
| `config/risk/risk.{yaml,json}` | daily-loss / position / exposure / notional / order-rate caps |

The SEBI compliance layer (effective 2026-04-01) is fully configurable.

## Testing

| Tier | Command | Coverage |
|------|---------|----------|
| Full platform | `./bin/arth test` | runs all three tiers below |
| C++ unit + property | `scripts/test.sh` | 4113 checks: money arithmetic, cost model, PnL, portfolio, round-trip ledger, trade gate, risk, order manager retries, market guard, strategies, matching engine, simulator |
| Python | `cd python && .venv/bin/python -m pytest -q` | 34 tests: paper ledger/engine/strategy, metrics, CLI smoke, datafeed normalization |
| TypeScript | `cd typescript && npm run typecheck` | type check + dashboard normalization |

All three tiers verified green before every release.

## Documentation

- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — deep dive into the engine's
  execution path, money model, and design decisions.
- [`docs/ROADMAP.md`](docs/ROADMAP.md) — prioritized future scope (live
  brokers, live feeds, DB persistence, strategy breadth, compliance).
- [`docs/CLI.md`](docs/CLI.md) — the `arth` command-line facade design
  (build / test / data / research / backtest / paper / livefeed / dash /
  db / config).
- [`CONTRIBUTING.md`](CONTRIBUTING.md) — how to build, test, and submit changes.
- [`CHANGELOG.md`](CHANGELOG.md) — release history.
- [`SECURITY.md`](SECURITY.md) — reporting vulnerabilities.
- [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md) — community guidelines.

## Development

- **Money** — always int64 paise; convert to/from rupees only at display or
  JSON boundaries via `llround`.
- **Configs** — the C++ engine parses JSON; YAML mirrors a human spec.
- **Order/fill sequence** — field order matters in the simulator data format;
  see the source before editing serialization.
- Style, testing, and PR guidance: [`CONTRIBUTING.md`](CONTRIBUTING.md).

## License

Distributed under the **MIT License**. See [`LICENSE`](LICENSE).