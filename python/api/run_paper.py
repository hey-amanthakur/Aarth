"""Live paper-trading engine + snapshot writer for the dashboard.

Replays a market-data NDJSON through the paper broker and cost model, and
writes data/live/snapshot.json that the TypeScript dashboard streams over WS.

This mirrors the C++ backtest economics for the *paper* tier (not live).

Composition root only: argument parsing and wiring. The game logic lives in
paper_engine / paper_ledger / paper_strategy / broker.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from research.data.charges import ChargeConfig
from api.broker import MockBroker
from api.paper_engine import PaperEngine
from api.paper_ledger import PaperLedger
from api.paper_strategy import DriftStrategy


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
    ledger = PaperLedger(args.capital, charge)
    strategy = DriftStrategy()
    broker.on_fill(ledger.on_fill)

    engine = PaperEngine(events, broker, ledger, strategy,
                         symbols=set(args.symbols) if args.symbols else None,
                         sleep_ms=args.sleep_ms)
    engine.run()

    snapshot = engine.snapshot()
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(snapshot, indent=2))
    print(f"wrote {out}: gross={snapshot['pnl']['gross_pnl']} "
          f"costs={snapshot['pnl']['trading_costs']} "
          f"net={snapshot['pnl']['net_after_tax']} "
          f"trades={len(ledger.roundtrips)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
