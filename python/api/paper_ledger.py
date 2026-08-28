"""Paper ledger: fill -> positions / round-trips / P&L accounting.

Owns the single responsibility of turning fills into a running economic state
(positions, weighted-average entry, round-trips, gross, costs and equity) that
a dashboard snapshot can render. Decoupled from venue and strategy (SRP).

Accounting semantics mirror the C++ ``Portfolio::apply_fill``:
  * ``positions`` is a signed map (+long / -short);
  * opens/extends use weighted-average cost;
  * partial closes realise P&L on the closed quantity only and keep the
    weighted-average basis for what remains;
  * a fill that flips side opens a fresh position at the fill price.
"""
from __future__ import annotations

import time
from dataclasses import dataclass

from api.broker import Fill, SideBuy
from research.data.charges import ChargeConfig


@dataclass
class RoundTrip:
    symbol: str
    strategy: str
    quantity: int
    entry_price: float
    exit_price: float
    gross: float
    costs_total: float
    net: float
    timestamp: str


class PaperLedger:
    def __init__(self, capital: float, charge: ChargeConfig):
        self.capital = capital
        self.charge = charge
        # Signed open positions: +quantity long, -quantity short.
        self.positions: dict[str, int] = {}
        # Weighted-average entry price (paise) of the current open position.
        self.entry_px: dict[str, int] = {}
        self.fills: list[dict] = []
        self.roundtrips: list[RoundTrip] = []
        self.equity = capital
        self.gross = 0.0
        self.costs_total = 0.0

    def on_fill(self, fill: Fill) -> None:
        c = self.charge.leg_cost_paise(fill.side, fill.quantity, fill.price_paise)
        cost_rs = c["total"] / 100.0
        self.costs_total += cost_rs
        self.fills.append({
            "order_id": fill.order_id, "symbol": fill.symbol,
            "strategy": fill.strategy, "side": fill.side,
            "quantity": fill.quantity, "price": fill.price_paise / 100.0,
            "timestamp": time.strftime("%H:%M:%S", time.gmtime(fill.ts_us / 1e6)),
        })

        sym, qty, px = fill.symbol, fill.quantity, fill.price_paise
        cur = self.positions.get(sym, 0)
        avg = self.entry_px.get(sym, px)

        if fill.side == SideBuy:
            if cur < 0:
                # Covering part/all of an open short.
                close = min(qty, -cur)
                if close > 0:
                    self._close(fill, sym, close, avg, px, cost_rs * close / qty)
                    cur += close
                rem = qty - close
                if rem > 0:  # fresh long opened beyond the short.
                    cur = rem
                    avg = px
            else:
                total = cur + qty
                avg = round((cur * avg + qty * px) / total)
                if avg == 0 and total == 0:
                    avg = px
                cur = total
        else:
            if cur > 0:
                # Closing part/all of an open long.
                close = min(qty, cur)
                if close > 0:
                    self._close(fill, sym, close, avg, px, cost_rs * close / qty)
                    cur -= close
                rem = qty - close
                if rem > 0:  # fresh short opened beyond the long.
                    cur = -rem
                    avg = px
            else:
                total = -cur + qty
                avg = round((-cur * avg + qty * px) / total)
                if avg == 0 and total == 0:
                    avg = px
                cur -= qty

        if cur:
            self.positions[sym] = cur
            self.entry_px[sym] = avg
        else:
            self.positions.pop(sym, None)
            self.entry_px.pop(sym, None)
        self.equity = self.capital + self.gross - self.costs_total

    def _close(self, fill: Fill, sym: str, close_qty: int,
               avg_px: int, px: int, cost_rs: float) -> None:
        """Realise P&L closing ``close_qty`` shares and append a round-trip."""
        if fill.side == SideBuy:      # covering a short
            g = close_qty * (avg_px - px)
        else:                         # closing a long
            g = close_qty * (px - avg_px)
        self.gross += g / 100.0
        self.roundtrips.append(RoundTrip(
            symbol=sym, strategy=fill.strategy, quantity=close_qty,
            entry_price=avg_px / 100.0, exit_price=px / 100.0,
            gross=round(g / 100.0, 2), costs_total=round(cost_rs, 2),
            net=round(g / 100.0 - cost_rs, 2),
            timestamp=time.strftime("%H:%M:%S", time.gmtime(fill.ts_us / 1e6)),
        ))