"""Live paper-trading engine + snapshot writer for the dashboard.

Replays a market-data NDJSON through the paper broker and cost model, and
writes data/live/snapshot.json that the TypeScript dashboard streams over WS.

This mirrors the C++ backtest economics for the *paper* tier (not live).
"""
from __future__ import annotations

import argparse
import json
import time
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from research.data.charges import ChargeConfig
from api.broker import MockBroker, Order, SideBuy, SideSell


def load_market(path: Path) -> list[dict]:
    """Read one market event per input line.

    The authoritative executed price is the trade print (`p`); when absent, fall
    back to the top-of-book mid. Produces exactly one event per NDJSON line so
    downstream timing/latency is not inflated by duplicate rows.
    """
    rows = []
    with path.open() as fh:
        for line in fh:
            line = line.strip()
            if not line or line[0] != "{":
                continue
            rec = json.loads(line)
            if "p" in rec:
                mid = int(rec["p"])
            else:
                b, a = rec["b"][0][0], rec["a"][0][0]
                mid = (b + a) // 2
            rows.append({"ts": rec["ts"], "symbol": rec["sym"], "mid": mid})
    rows.sort(key=lambda r: r["ts"])
    return rows


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default="data/raw/market.ndjson")
    ap.add_argument("--charges", default="config/charges/india/2026-04-01/equity_intraday.json")
    ap.add_argument("--capital", type=float, default=10_00_000.0)
    ap.add_argument("--out", default="data/live/snapshot.json")
    ap.add_argument("--symbols", nargs="*", default=None)
    ap.add_argument("--sleep-ms", type=float, default=20)
    args = ap.parse_args()

    events = load_market(Path(args.data))
    charge = ChargeConfig.load(args.charges)
    broker = MockBroker(base_latency_us=1500, jitter_us=400, seed=3)
    selected = args.symbols

    import research.data.loader as loader
    # history per symbol for the drift strategy
    hist: dict[str, list[int]] = {}
    positions: dict[str, int] = {}
    fills: list[dict] = []
    roundtrips: list[dict] = []
    equity = args.capital
    gross = 0.0
    costs_total = 0.0
    entry_px: dict[str, int] = {}
    entry_qty: dict[str, int] = {}

    def on_fill(fill):
        nonlocal equity, gross, costs_total
        c = charge.leg_cost_paise(fill.side, fill.quantity, fill.price_paise)
        cost_rs = c["total"] / 100.0
        costs_total += cost_rs
        fills.append({"order_id": fill.order_id, "symbol": fill.symbol,
                      "strategy": fill.strategy, "side": fill.side,
                      "quantity": fill.quantity, "price": fill.price_paise / 100.0,
                      "timestamp": time.strftime("%H:%M:%S", time.gmtime(fill.ts_us / 1e6))})
        sym = fill.symbol
        if fill.side == SideBuy:
            if sym not in positions:
                entry_px[sym] = fill.price_paise
                entry_qty[sym] = fill.quantity
            else:
                old = positions[sym]
                wp = (old * entry_px[sym] + fill.quantity * fill.price_paise) / (old + fill.quantity)
                entry_px[sym] = int(wp)
                entry_qty[sym] = old + fill.quantity
            positions[sym] = fill.quantity + positions.get(sym, 0)
        else:
            qty = positions.get(sym, 0)
            if qty > 0:
                g = fill.quantity * (fill.price_paise - entry_px.get(sym, fill.price_paise))
                gross += g / 100.0
                net = g / 100.0 - cost_rs
                roundtrips.append({"symbol": sym, "strategy": fill.strategy,
                                   "quantity": fill.quantity,
                                   "entry_price": entry_px.get(sym, 0) / 100.0,
                                   "exit_price": fill.price_paise / 100.0,
                                   "gross": round(g / 100.0, 2),
                                   "costs_total": round(cost_rs, 2),
                                   "net": round(net, 2),
                                   "timestamp": time.strftime("%H:%M:%S", time.gmtime())})
                positions[sym] = 0
        equity = args.capital + gross - costs_total

    broker.on_fill(on_fill)

    # run the simulation
    next_ev = iter(events)
    for ev in next_ev:
        sym = ev["symbol"]
        if selected and sym not in selected:
            continue
        mid = ev["mid"]
        broker.set_price(sym, mid)
        hist.setdefault(sym, []).append(mid)
        h = hist[sym]
        if len(h) > 20:
            h.pop(0)
        if len(h) < 20:
            continue
        ups = sum(1 for i in range(1, len(h)) if h[i] > h[i - 1])
        frac = ups / (len(h) - 1)
        if positions.get(sym, 0) > 0:
            # exit when drift fades or take a small profit target / stop
            held = positions.get(sym, 0)
            entry = entry_px.get(sym, mid)
            ret = (mid - entry) / entry if entry else 0
            if frac < 0.45 or ret > 0.006 or ret < -0.004:
                o = Order(symbol=sym, strategy="paper_drift", side=SideSell,
                          order_type="MARKET", quantity=held,
                          created_us=ev["ts"])
                broker.place(o)
        elif frac >= 0.6:
            o = Order(symbol=sym, strategy="paper_drift", side=SideBuy,
                      order_type="MARKET", quantity=50,
                      created_us=ev["ts"])
            broker.place(o)
        time.sleep(args.sleep_ms / 1000.0)

    # snapshot
    snapshot = {
        "market_open": True,
        "kill_switch": False,
        "pnl": {
            "capital": args.capital,
            "today_pnl": round(gross, 2) - round(costs_total, 2),
            "gross_pnl": round(gross, 2),
            "trading_costs": round(costs_total, 2),
            "tax_provision": 0.0,
            "net_after_tax": round(gross - costs_total, 2),
        },
        "risk": {
            "daily_loss": 0.0,
            "daily_loss_limit": 10000.0,
            "positions_limit": 20,
            "max_drawdown_pct": 0.0,
            "rejected_orders": 0,
        },
        "positions": [{"symbol": s, "quantity": q, "avg_price": entry_px.get(s, 0) / 100.0,
                       "realized_pnl": gross, "last_price": hist[s][-1] / 100.0}
                      for s, q in positions.items() if q != 0],
        "fills": fills,
        "roundtrips": roundtrips,
        "strategies": [{"name": "paper_drift", "status": "ACTIVE",
                        "pnl": round(gross - costs_total, 2),
                        "signals": len(hist), "trades": len(roundtrips)}],
        "equity": [{"ts": int(time.time()), "equity": round(equity, 2),
                    "cumulative_pnl": round(gross - costs_total, 2)}],
    }
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(snapshot, indent=2))
    print(f"wrote {args.out}: gross={snapshot['pnl']['gross_pnl']} "
          f"costs={snapshot['pnl']['trading_costs']} "
          f"net={snapshot['pnl']['net_after_tax']} trades={len(roundtrips)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
