# ARTH Architecture

This document is the deep-dive companion to the
[README](../README.md). It explains why ARTH is shaped the way it is, how an
order travels from a market tick to the ledger, and the invariants every
contributor must preserve.

---

## 1. Design goals

ARTH exists to answer one question for intraday Indian equities: **does the
expected edge, net of all transaction friction and tax, actually clear a
positive return?**

The platform enforces three non-negotiables:

1. **No trade unless it clears costs.** The trade gate is a hard gate, not a
   hint. A `REJECT` is a correct answer.
2. **Money is integer.** Every monetary value is `int64` **paise**
   (₹0.01 = 1 paise). Float drift is a correctness vulnerability, and float
   reconstructing money at JSON boundaries is treated as a bug
   (see [Money model](#3-the-money-model)).
3. **Fail safe, never trade back.** A kill switch, hard risk limits, and a
   feed-quality guard must each be able to stop new orders *independently* of
   strategy logic.

## 2. The three tiers

| Tier | Path | Responsibility | Producer/Consumer |
|------|------|----------------|-------------------|
| Engine | `cpp/` | Execution of the core rule: cost model → gate → risk → OMS → venue → accounting | Consumes **JSON** configs and NDJSON feeds; emits JSON reports |
| Research/Paper | `python/` | Validate the edge statistically; mirror engine economics in a paper broker; produce the dashboard snapshot | Mirrors C++ semantics exactly |
| Dashboard | `typescript/` | Stream operations state (WebSocket `:8787`, REST `:8788`) | Serdes the snapshot into `DashboardState` |

The **accounting ledger** (`sql/`) is the system-of-record used across tiers.

### Why the tier split?

- The engine is one small, testable binary. Its surface area is deliberately
  narrow: **JSON in, JSON out**.
- The research tier can iterate quickly (metrics, walk-forward) without
  recompiling.
- The dashboard never talks to a broker; it only reads normalized state, so a
  UI bug can never affect trading.
- The paper tier re-implements engine semantics in Python on purpose: two
  implementations agreeing is a stronger correctness signal than one.

## 3. The money model

```
rupees  -> paise:   llround(rupees * 100)          // boundary only
paise   -> rupees:  to_rupees(paise)               // display/JSON only
product of two money values:  mul_money(a, b)      // saturating, no wrap
```

- `Money` is `int64_t` paise
  (`cpp/include/arth/types.hpp`).
- **All accounting is integer arithmetic.** Doubles appear only as
  dimensionless ratios (percentages, Sharpe) and at the input/output boundary.
- Booleans about money are always integer comparisons (`<=`, `>`).
- Trade JSON uses **suffixed `*_paise` int fields** (`gross_paise`,
  `net_paise`, `costs_total_paise`, `tax_provision_paise`,
  `net_after_tax_paise`) next to the original rupees doubles, so no consumer
  ever *reconstructs* money from a float.

## 4. Execution path: a tick becomes a fill

```
MarketEvent (quote/print)
   │
   ▼
MarketDataFeed.update() ──► books + MarketStateSnapshot (last/prev price, ts)
   │                              │
   │                              ▼
   │                        MarketGuard.approve(symbol,px,ts,market)
   │                              │  (stale / tick-jump / volatility)
   │                              ▼
   ▼                    RiskEngine.approve_new_order(order, portfolio, market,
IStrategy.onMarketEvent()         notional, exposure pcts, ts_us)
   │                              │  (daily loss, positions, exposure,
   │  IExecution.submit(order,     │   notional, order rate, drawdown, kill)
   │       projected_exit_paise)   │
   ▼                              ▼
TradeGateway.submit() ───►  TradeGate.evaluate(prop, book, risk_buffer)
                                   │  (costs both legs + slippage + tax)
                                   ▼
                             approved? ──► NO: reject, record reason
                                   │
                                   ▼ YES
                       OrderManager.submit(order)  ──► IBroker.place(order)
                                   │                        │
                                   │                     venue ack/retry
                                   ▼                        │
                       OrderManager.on_fill(fill) ◄─────────┘
                                   │
                                   ▼
                    Portfolio.apply_fill + RoundTripLedger.record_fill
                                   │  (FIFO round-trips, realized net)
                                   ▼
                         RiskEngine.on_fill(mtm_pnl)
                                   │  (daily-loss feedback loop)
                                   ▼
                              report / snapshot
```

### 4.1 The trade gate (the centrepiece)

`TradeGate::evaluate` (`cpp/src/accounting/trade_gate.cpp`) answers:

> Given a mid-based entry projection and a mid-based projected exit, does the
> minimum expected gross move clear **all** costs on the way in **and** out,
> plus slippage, plus the risk buffer?

Costs are *not* estimated from the projected prices — the cost model’s charge
table (`brokerage`, `STT`, `exchange_fee`, `sebi_fee`, `stamp_duty`, `gst`)
is applied to turnover, and tax is provisioned on the **unrounded** expected
net. Slippage crossing the spread is charged **once**, on the projections,
never double-counted (`slippage_paise`).

A `TradeDecision` carries `expected_net_paise` and `margin_ratio`
(`expected_net / |expected_gross|`) so the caller can vet *how much* of the
edge remains after friction.

### 4.2 Risk: layered, single-purpose checks

Risk is deliberately split along responsibilities:

- `MarketGuard` (`cpp/src/risk/risk_engine.cpp`) — **feed quality**. Stale
  data beyond `stale_data_timeout_ms`, absurd single-tick jumps
  (`max_tick_jump_pct`), and intraday volatility breaches
  (`volatility_limit_pct`) block the symbol. Exists so feed semantics never
  touch order-level limits (SRP).
- `RiskEngine` — **order and portfolio limits** plus the kill switch:
  daily loss, max total positions, per-symbol position/exposure (both
  absolute paise and percentage), order notional, orders-per-second throttle,
  and drawdown. `approve_new_order` receives the *true* order notional
  explicitly (a MARKET order has no limit price, so the caller passes
  `quantity × mid`).
- **DIP**: the engine depends on `IMarketGuard`, and callers inject the
  concrete `MarketGuard` (or a mock). No hard-coded dependencies into
  implementation details.

### 4.3 Order management: no duplicate orders

`OrderManager` (`cpp/src/execution/order_manager.cpp`) assigns the order id,
notifies the sink, and submits. A submission that the venue rejects with a
**transient** reason (`timeout`, `reconnect`, `rate_limit`) may be retried up
to `max_retries`; a **final** rejection (`insufficient margin`, …) is never
re-sent. This split (`Attempt::ACCEPTED / RETRYABLE / REJECTED`) fixes the
class of bugs where a hard rejection was re-submitted and duplicated on the
wire.

Fills reach the OMS through `IOrderSink::on_fill`, which keeps stored order
status/filled quantity accurate — `find()` never returns stale state. The
venue contract (`IBroker::place`) carries no fill callback (ISP): fill
delivery is the sink’s job.

### 4.4 Matching and simulation

The backtest venue (`MatchingEngine`, `cpp/src/backtest/matching_engine.cpp`)
matches resting orders against arriving quotes and trade prints on
best-bid/ask, honouring the participation rate. A latency model pushes
`ACTIVATE`/`CANCEL` events onto a time-ordered event queue; the simulator’s
loop pops events by `(time, sequence)` and replays fills back through
`account_fill` → OMS → portfolio → ledger.

At the end of the session the simulator flattens open positions
(`EOD_FLATTEN`), then produces `session.{summary,orders,fills,trades}` plus a
**verdict** (`verdict_decider`) from headline metrics: trade count, net P&L,
profit factor, risk/return. `REJECT` exits non-zero (code 2) — see the README.

## 5. Strategies

- Strategies implement `IStrategy` (`onMarketEvent`,
  `onFill`, `reset`, `stats`).
- They are constructed **only** through a class-name registry
  (`StrategyRegistry`, `cpp/include/arth/strategy/strategy.hpp`). Each
  concrete strategy self-registers at static-init time (OCP), so adding a
  strategy never edits a dispatcher.
- Position and entry-price bookkeeping is shared via `PositionTracker`
  (`cpp/include/arth/strategy/position_tracker.hpp`) — the momentum and
  mean-reversion strategies used to duplicate it (DRY/LSP).
- Strategies call `IExecution::submit(Order, projected_exit)` — they propose,
  they never execute. The `TradeGateway` is the *only* implementer of
  `IExecution`, so a strategy cannot bypass the gate.

Current strategies:

| Strategy | Idea | Config |
|----------|------|--------|
| `MomentumStrategy` | Long trend-following on fraction-of-up-moves; exits on trend fade or stop loss | `momentum_v3` |
| `MeanReversionStrategy` | Z-score entry below `z_entry`; exit on reversion or stop band | `mean_reversion_v1` |
| `OrderBookImbalanceStrategy` | Trades direction of level-1 liquidity pressure when spread is tight | `orderbook_imbalance_v1` |

## 6. Accounting

`Portfolio` applies fills to signed positions with weighted-average entry
prices and realized P&L, and exposes positions/notional to the risk engine via
`IPortfolio`. `RoundTripLedger`
(`cpp/include/arth/backtest/round_trip_ledger.hpp`) attributes fills into FIFO
round trips, bookkeeps per-leg `CostBreakdown`s, nets them after tax, and
observes realized net back into the risk engine for the daily-loss feedback
loop.

All of this is mirrored in Python by `api/paper_ledger.py`
(same `Portfolio::apply_fill` semantics, FOK shorts, flat-book cleanup).

## 7. Paper tier and dashboard

`python/api/run_paper.py` is a **composition root only** — it parses
arguments and wires `PaperEngine` / `PaperLedger` / `DriftStrategy` / broker.
It replays a feed, computes costs with the same charge model, and writes
`data/live/snapshot.json`. The TypeScript server
(`typescript/src/server.ts`, `state.ts`) polls the snapshot for changes and
normalizes it into a `DashboardState`, streaming it to connected clients over
WebSocket (`:8787`) and serving it via REST (`:8788`).

## 8. Accounting database

`sql/schema.sql` models the ledger: `orders`, `fills` (+ generated
`gross_notional_paise`), `trade_costs` (immutable per-fill leg), `positions`,
`ledger` (append-only events), `round_trips`, and the `v_platform_pnl` /
`v_roundtrip_quality` views. Indexes are chosen for the actual queries:
FIFO attribution (`fills(symbol, timestamp_us)`), audit trails
(`ledger(order_id)`, `ledger(fill_id)`, `ledger(ts)`), and
strategy/time-bucketed P&L (`round_trips(strategy)`, `round_trips(closed_at)`).

Design rule: **the DB is a ledger, never mutated.** To correct an error,
append a corrective entry.

## 9. Testing strategy

Tests are the safety net around a trading rule set, so they mirror the phases
of this project:

- **Money arithmetic** — overflow/saturation, boundary conversions
  (`test_hardening.cpp`).
- **Cost model & trade gate** — the gate refuses trades whose edge doesn’t
  clear friction; tax provisions on unrounded net
  (`test_cost_model.cpp`, `test_hardening.cpp`).
- **Risk** — every limit, plus an injected `IMarketGuard` mock proving DIP.
- **Order manager** — fill/status tracking and the no-retry-on-final-reject
  guarantee.
- **Strategies** — signal generation at small lookbacks, exit-on-trend-fade,
  using a passive `IExecution` stub.
- **Extracted components** — feed, ledger, loader, verdict decider
  (`test_solid.cpp`).
- **Property tests** — accounting invariants (gross matches manual
  round-trips, net ≤ gross − costs, tax scales with net).

Python and TypeScript guard the mirror tiers (pytest: ledger/engine/strategy
and the dashboard normalizer; `tsc --noEmit` strictly).

### Command

```bash
./scripts/test.sh          # C++: all unit + property checks
cd python && .venv/bin/python -m pytest -q
cd typescript && npm run typecheck
```

## 10. Development invariants checklist

Before merging, confirm each invariant still holds:

- [ ] Money stays int64 paise end-to-end.
- [ ] The gate can still independently refuse any trade.
- [ ] Kill switch + hard limits still stop new orders without strategy help.
- [ ] New strategies register, they don’t `if/else`.
- [ ] No dead exports added; removed APIs stay removed.
- [ ] All three tiers green.