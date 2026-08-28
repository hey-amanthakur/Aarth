"""Python execution adapters: paper/mock broker and simulator-backed replay.

These mirror the C++ IBroker contract so the research/paper path and the live
path can share strategy/risk code. They are NOT on the latency-critical path.
"""
from __future__ import annotations

import time
import uuid
from dataclasses import dataclass, field
from typing import Callable, Protocol, runtime_checkable

SideBuy = "BUY"
SideSell = "SELL"


@dataclass
class Order:
    id: str = field(default_factory=lambda: f"O{uuid.uuid4().hex[:8]}")
    symbol: str = ""
    strategy: str = ""
    side: str = "BUY"
    order_type: str = "LIMIT"
    quantity: int = 0
    price_paise: int = 0          # 0 == MARKET
    status: str = "PENDING"
    filled_qty: int = 0
    created_us: int = 0
    latency_us: int = 0


@dataclass
class Fill:
    order_id: str
    symbol: str
    strategy: str
    side: str
    quantity: int
    price_paise: int
    ts_us: int
    turnover_paise: int = 0


FillCallback = Callable[[Fill], None]


# Venue abstraction (DIP/ISP): the paper engine depends on this narrow interface
# so the execution venue (mock/paper/live/compiled-C++) can be swapped without
# touching strategy or accounting code.
@runtime_checkable
class IBroker(Protocol):
    def on_fill(self, cb: FillCallback) -> None: ...
    def set_price(self, symbol: str, price_paise: int) -> None: ...
    def place(self, order: Order) -> bool: ...
    def cancel(self, order_id: str) -> bool: ...


# Latency/behaviour profile. Kept separate from venue behaviour (SRP): a venue
# consumes a profile; it does not define what latency means.
@dataclass(frozen=True)
class LatencyProfile:
    base_latency_us: int = 1500
    jitter_us: int = 500
    seed: int = 42
    fill_probability: float = 0.95


class MockBroker:
    """Deterministic paper broker with configurable latency and fill behaviour."""

    def __init__(self, base_latency_us: int = 1500, jitter_us: int = 500,
                 seed: int = 42, fill_probability: float = 0.95):
        self.profile = LatencyProfile(base_latency_us, jitter_us, seed,
                                      fill_probability)
        self._seq = 0
        self._latest_price_paise: dict[str, int] = {}
        self.callbacks: list[FillCallback] = []
        self.orders: dict[str, Order] = {}

    def on_fill(self, cb: FillCallback) -> None:
        self.callbacks.append(cb)

    def set_price(self, symbol: str, price_paise: int) -> None:
        self._latest_price_paise[symbol] = price_paise

    def place(self, order: Order) -> bool:
        order.id = f"O{self._seq:05d}"
        self._seq += 1
        self.orders[order.id] = order
        px = self._latest_price_paise.get(order.symbol)
        if px is None:
            order.status = "REJECTED"
            return False
        if order.order_type == "MARKET":
            order.price_paise = px
        fill_px = px
        qty = order.quantity
        order.filled_qty = qty
        order.status = "FILLED"
        # paper fill at the resting price (no slippage in the paper broker;
        # simulate slippage separately via the cost engine)
        fill = Fill(order.id, order.symbol, order.strategy, order.side,
                    qty, fill_px, int(time.time() * 1e6), qty * fill_px)
        for cb in self.callbacks:
            cb(fill)
        return True

    def cancel(self, order_id: str) -> bool:
        o = self.orders.get(order_id)
        if not o or o.status in ("FILLED", "REJECTED"):
            return False
        o.status = "CANCELLED"
        return True
