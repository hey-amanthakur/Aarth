"""Shared paper-trading strategy: order-book drift.

The strategy is deliberately decoupled from venue and accounting concerns
(SRP/DIP): `feed()` is pure signal generation over a per-symbol history and
returns *orders* to place. Position sizing/entry/exit thresholds live here;
wire them to a broker + ledger in an engine.
"""
from __future__ import annotations

import time
from typing import Optional

from api.broker import Order, SideBuy, SideSell


class DriftStrategy:
    """Micro drift strategy: buys on a rising fraction of up-moves, exits when
    drift fades or a small profit/stop target is hit."""

    def __init__(self, lookback: int = 20, entry_th: float = 0.6,
                 exit_th: float = 0.45, take_profit: float = 0.006,
                 stop_loss: float = -0.004, qty: int = 50):
        self.lookback = lookback
        self.entry_th = entry_th
        self.exit_th = exit_th
        self.take_profit = take_profit
        self.stop_loss = stop_loss
        self.qty = qty
        self._hist: dict[str, list[int]] = {}

    def _up_fraction(self, symbol: str, mid: int) -> float:
        hist = self._hist.setdefault(symbol, [])
        hist.append(mid)
        if len(hist) > self.lookback:
            hist.pop(0)
        if len(hist) < self.lookback:
            return -1.0
        ups = sum(1 for i in range(1, len(hist)) if hist[i] > hist[i - 1])
        return ups / (len(hist) - 1)

    def feed(self, symbol: str, mid: int, qty_held: int = 0,
             entry_px: Optional[int] = None, ts_us: Optional[int] = None
             ) -> list[Order]:
        ts = int(time.time() * 1e6) if ts_us is None else int(ts_us)
        frac = self._up_fraction(symbol, mid)
        if frac < 0:
            return []
        if qty_held > 0:
            if frac < self.exit_th:
                return [self._exit_order(symbol, qty_held, ts)]
            if entry_px:
                ret = (mid - entry_px) / entry_px
                if ret > self.take_profit or ret < self.stop_loss:
                    return [self._exit_order(symbol, qty_held, ts)]
            return []
        if frac >= self.entry_th:
            return [Order(symbol=symbol, strategy="paper_drift", side=SideBuy,
                          order_type="MARKET", quantity=self.qty, created_us=ts)]
        return []

    def _exit_order(self, symbol: str, qty: int, ts: int) -> Order:
        return Order(symbol=symbol, strategy="paper_drift", side=SideSell,
                     order_type="MARKET", quantity=qty, created_us=ts)
