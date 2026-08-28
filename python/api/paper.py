"""Threaded/async paper-trading harness that replays live market data through
the same strategy + risk + cost pipeline, streaming outcomes for the dashboard.

This is the "paper trading" tier: it uses production strategy/risk code and
only swaps the execution venue (MockBroker / live adapter).
"""
from __future__ import annotations

import asyncio
import json
import time
from pathlib import Path
from typing import Iterable

from research.data.charges import ChargeConfig
from api.broker import MockBroker, Order, SideBuy, SideSell


class IdeaStrategy:
    """Micro example strategy for the paper harness (order-book drift).

    A real deployment plugs in the compiled C++ engine (via a bridge) for the
    latency-critical path; this Python strategy demonstrates the paper flow.
    """

    def __init__(self, symbols, lookback: int = 20, entry_th: float = 0.6,
                 qty: int = 50):
        self.symbols = symbols
        self.lookback = lookback
        self.entry_th = entry_th
        self.qty = qty
        self._hist: dict[str, list[int]] = {}

    def feed(self, symbol: str, mid: int) -> list[Order]:
        orders = []
        hist = self._hist.setdefault(symbol, [])
        hist.append(mid)
        if len(hist) > self.lookback:
            hist.pop(0)
        if len(hist) < self.lookback:
            return orders
        # fraction of up-moves in the window
        ups = sum(1 for i in range(1, len(hist)) if hist[i] > hist[i - 1])
        frac = ups / (len(hist) - 1)
        if frac >= self.entry_th:
            o = Order(symbol=symbol, strategy="paper_drift", side=SideBuy,
                      order_type="MARKET", quantity=self.qty,
                      created_us=int(time.time() * 1e6))
            orders.append(o)
        return orders
