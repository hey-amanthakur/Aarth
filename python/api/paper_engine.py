"""Paper engine: wires strategy -> broker -> ledger over replayed market data.

Composition root (SRP): owns the replay loop and the dashboard snapshot; the
strategy, broker and ledger stay decoupled and independently testable.
"""
from __future__ import annotations

import time
from typing import Iterable, Optional

from api.broker import IBroker, MockBroker
from api.paper_ledger import PaperLedger
from api.paper_strategy import DriftStrategy


class PaperEngine:
    def __init__(self, events: Iterable[dict], broker: IBroker,
                 ledger: PaperLedger, strategy: DriftStrategy,
                 symbols: Optional[set[str]] = None,
                 sleep_ms: float = 0.0):
        self.events = events
        self.broker = broker
        self.ledger = ledger
        self.strategy = strategy
        self.symbols = symbols
        self.sleep_ms = sleep_ms
        self.hist: dict[str, list[int]] = {}
        self.last_tick_ts = 0

    def run(self) -> None:
        for ev in self.events:
            sym = ev["symbol"]
            if self.symbols and sym not in self.symbols:
                continue
            mid = ev["mid"]
            ts = ev["ts"]
            self.last_tick_ts = ts
            self.hist.setdefault(sym, []).append(mid)
            self.broker.set_price(sym, mid)
            qty_held = self.ledger.positions.get(sym, 0)
            entry = self.ledger.entry_px.get(sym)
            for order in self.strategy.feed(sym, mid, qty_held, entry, ts):
                self.broker.place(order)
            if self.sleep_ms > 0:
                time.sleep(self.sleep_ms / 1000.0)

    def snapshot(self) -> dict:
        led = self.ledger
        net = round(led.gross - led.costs_total, 2)
        return {
            "market_open": True,
            "kill_switch": False,
            "pnl": {
                "capital": led.capital,
                "today_pnl": round(led.gross, 2) - round(led.costs_total, 2),
                "gross_pnl": round(led.gross, 2),
                "trading_costs": round(led.costs_total, 2),
                "tax_provision": 0.0,
                "net_after_tax": net,
            },
            "risk": {
                "daily_loss": 0.0,
                "daily_loss_limit": 10000.0,
                "positions_limit": 20,
                "max_drawdown_pct": 0.0,
                "rejected_orders": 0,
            },
            "positions": [
                {"symbol": s, "quantity": q,
                 "avg_price": led.entry_px.get(s, 0) / 100.0,
                 "realized_pnl": led.gross,
                 "last_price": h[-1] / 100.0}
                for s, q in led.positions.items() if q != 0
                for h in [self.hist.get(s, [])]
            ],
            "fills": led.fills,
            "roundtrips": [
                {"symbol": rt.symbol, "strategy": rt.strategy,
                 "quantity": rt.quantity, "entry_price": rt.entry_price,
                 "exit_price": rt.exit_price, "gross": rt.gross,
                 "costs_total": rt.costs_total, "net": rt.net,
                 "timestamp": rt.timestamp}
                for rt in led.roundtrips
            ],
            "strategies": [{
                "name": "paper_drift", "status": "ACTIVE", "pnl": net,
                "signals": len(self.hist), "trades": len(led.roundtrips),
            }],
            "equity": [{"ts": self.last_tick_ts, "equity": round(led.equity, 2),
                        "cumulative_pnl": net}],
        }
