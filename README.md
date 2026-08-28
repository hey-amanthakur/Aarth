# ARTH — Cost-Aware Low-Latency Algorithmic Trading for Indian Markets

ARTH refuses to trade unless expected edge clears **all** transaction costs.
A strategy that returns `REJECT` is a *successful* platform outcome — it
refused to lose money to fees, slippage, and taxes.

> **Core rule**
> `ExpectedEdge − costs − slippage − taxes > risk_buffer` → **TRADE**
> otherwise → **NO TRADE** (REJECT)

Money is always **int64 paise** (₹0.01 = 1 paise). No floats in accounting.

---

## Repo layout

```
cpp/            C++ engine — cost model, accounting, risk, strategies, matching
                engine, event-driven backtest simulator, CLI, market-data generator
python/         Research & ops tier — cost model mirror, metrics, paper trading,
                dashboard snapshot writer
typescript/     Operations dashboard — WS/REST server + control-center UI
config/         YAML (human spec) + JSON (machine) — charges, strategies, risk, instruments
sql/            PostgreSQL accounting schema + seed (audit trail)
scripts/        build / test / backtest / paper-trade / emergency-kill / backup / gen-data
docker/         docker-compose for the Postgres accounting DB
data/           raw feeds, backtest artifacts, live paper snapshot
```

## Stack

- **C++ (clang++)** — low-latency core. Compiled with a `Makefile` (cmake not
  required on the reference machine). Vendored `nlohmann/json`.
- **Python 3** — research/validation/paper tier (`python/.venv`, numpy/pandas).
- **TypeScript/Node** — dashboard (WebSocket + REST, `ws`).
- **PostgreSQL 16** — accounting ledger (via Docker).

---

## Build & test (C++ core)

```bash
scripts/build.sh        # compile engine + tools + tests
scripts/test.sh         # run all 4026 unit+property checks
```

Everything passes: cost model, PnL, portfolio, ledger, trade gate, risk
engine, strategies, broker/OMS/gateway, latency, matching engine, simulator.

## Generate a market feed

```bash
scripts/gen-data.sh data/raw/market.ndjson
```

Compact NDJSON: `{"ts":<us>,"sym":"SYM","b":[[px,qty]x5],"a":[[px,qty]x5],...}`.
Depth levels step away from best (bug fixed in the generator).

## Research (edge vs cost)

```bash
python/.venv/bin/python python/research/run_research.py \
  --data data/raw/market.ndjson \
  --charges config/charges/india/2026-04-01/equity_intraday.json \
  --symbols RELIANCE HDFCBANK TCS INFY
```

Produces a per-symbol, cost-aware report (gross/net, Sharpe, drawdown, costs)
plus a confidence interval on net edge and a **REJECT / APPROVE** verdict that
must clear costs.

## C++ cost-aware backtest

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
net-after-tax, and a verdict. **REJECT → exit code 2** (a valid outcome).

> **Note:** strategy configs ship in both `.yaml` (human spec) and `.json`.
> The C++ engine parses **JSON**.

## Paper trade + dashboard

```bash
scripts/paper-trade.sh   # runs paper engine -> data/live/snapshot.json -> dashboard
```

- Paper engine: `python/api/run_paper.py` (replays feed through a cost model,
  tracks positions/round-trips, writes the snapshot).
- Dashboard server: WS on `:8787`, REST on `:8788`.
  Open `http://localhost:8788/` for the control center (capital, P&L
  gross/costs/net-after-tax, risk, equity curve, strategies, positions,
  round-trips).

## Accounting DB (PostgreSQL)

```bash
docker compose -f docker/docker-compose.yml up -d db
docker compose -f docker/docker-compose.yml exec -T db psql -U arth -d arth < sql/schema.sql
docker compose -f docker/docker-compose.yml exec -T db psql -U arth -d arth < sql/seed.sql
```

`orders`, `fills`, `trade_costs`, `positions`, `ledger`, `round_trips` plus
`v_roundtrip_quality` and `v_platform_pnl` views. All money integer paise.
Seed demonstrates a round trip whose gross +₹300 is wiped by ₹294 costs →
net −₹44.40 (such trades must be rejected).

## Operations scripts

| Script                    | Purpose                                        |
|---------------------------|------------------------------------------------|
| `scripts/build.sh`        | compile the C++ core + tests                   |
| `scripts/test.sh`         | run the full test suite                        |
| `scripts/gen-data.sh`     | generate synthetic market feed                 |
| `scripts/backtest.sh`     | run a cost-aware backtest                      |
| `scripts/paper-trade.sh`  | paper engine + dashboard                       |
| `scripts/emergency-kill.sh`| stop all Arth processes (kill switch)          |
| `scripts/backup.sh`       | tar config/sql/scripts/docs/python/typescript  |
| `run_demo.sh`             | end-to-end demo (research → backtest → verdict)|

## Configuration

- `config/charges/india/2026-04-01/*.json` — brokerage, STT, exchange,
  **SEBI fee (₹10/crore = 1000 paise/crore)**, stamp duty, GST, slippage.
- `config/strategies/*.{yaml,json}` — momentum_v3, mean_reversion_v1,
  orderbook_imbalance_v1.
- `config/risk/risk.{yaml,json}` — daily loss / exposure / order-notional caps.

> The SEBI compliance layer (effective 2026-04-01) is configurable.

## Development notes

- `rg` unavailable → use `grep`.
- C++ reads JSON configs; YAML is the human/Python spec.
- Order/fill field order matters (see simulator data format in source).
