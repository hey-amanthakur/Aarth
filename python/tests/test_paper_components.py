"""Tests for the SOLID-refactored paper components: strategy, ledger, broker
and engine. These lock in the behaviour extracted from run_paper.main (SRP).
"""
from __future__ import annotations

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from api.broker import Fill, IBroker, LatencyProfile, MockBroker, Order, SideBuy
from api.paper_engine import PaperEngine
from api.paper_ledger import PaperLedger
from api.paper_strategy import DriftStrategy


class _ZeroCharge:
    """Minimal cost stub so ledger tests need no heavy deps."""
    def leg_cost_paise(self, side, qty, px):
        return {"total": 0}


def _fill(sym, side, qty, px, oid="X", ts=1_000):
    return Fill(order_id=oid, symbol=sym, strategy="paper_drift", side=side,
                quantity=qty, price_paise=px, ts_us=ts, turnover_paise=qty * px)


# --------------------------------------------------------------------------
# DriftStrategy (SRP/DIP: pure signal generation)
# --------------------------------------------------------------------------
def test_drift_requires_history_before_signal():
    s = DriftStrategy(lookback=3, qty=10)
    assert s.feed("S", 100, ts_us=1) == []
    assert s.feed("S", 101, ts_us=2) == []      # still not enough bars


def test_drift_buys_on_strength():
    s = DriftStrategy(lookback=2, entry_th=0.6, qty=10)
    s.feed("S", 100, ts_us=1)
    orders = s.feed("S", 101, ts_us=2)          # frac up = 1.0 >= 0.6, flat
    assert len(orders) == 1
    assert orders[0].side == SideBuy
    assert orders[0].quantity == 10


def test_drift_exits_when_signal_fades():
    s = DriftStrategy(lookback=2, exit_th=0.45, qty=10)
    s.feed("S", 100, ts_us=1)
    orders = s.feed("S", 99, ts_us=2, qty_held=10, entry_px=100)
    assert len(orders) == 1
    assert orders[0].side == "SELL"
    assert orders[0].quantity == 10


# --------------------------------------------------------------------------
# PaperLedger (SRP: fill accounting)
# --------------------------------------------------------------------------
def test_ledger_records_roundtrip_and_equity():
    led = PaperLedger(capital=1_000_000.0, charge=_ZeroCharge())
    led.on_fill(_fill("S", SideBuy, 100, 10_000))
    assert led.positions["S"] == 100
    assert led.roundtrips == []

    led.on_fill(_fill("S", "SELL", 100, 10_500))
    assert len(led.roundtrips) == 1
    assert led.roundtrips[0].gross == 500.0   # 100 * (10500-10000) / 100
    assert not led.positions.get("S")          # book is flat
    assert led.equity == pytest.approx(1_000_500.0)


def test_ledger_weights_entry_price_on_add():
    led = PaperLedger(capital=100_000.0, charge=_ZeroCharge())
    led.on_fill(_fill("S", SideBuy, 100, 10_000))
    led.on_fill(_fill("S", SideBuy, 100, 11_000))
    assert led.positions["S"] == 200
    assert led.entry_px["S"] == 10_500      # weighted average


def test_ledger_handles_partial_sell():
    led = PaperLedger(capital=100_000.0, charge=_ZeroCharge())
    led.on_fill(_fill("S", SideBuy, 100, 10_000))
    # Sell only 40 of the 100 held. P&L realises on 40; 60 stay open at basis.
    led.on_fill(_fill("S", "SELL", 40, 10_500))
    assert len(led.roundtrips) == 1
    assert led.roundtrips[0].quantity == 40
    assert led.roundtrips[0].gross == 200.0    # 40 * (10500-10000)/100
    assert led.positions["S"] == 60            # remainder stays open
    assert led.entry_px["S"] == 10_000          # basis preserved

    # Closing the remaining 60 realizes 40 *-60 at the same basis.
    led.on_fill(_fill("S", "SELL", 60, 10_400))
    assert len(led.roundtrips) == 2
    assert led.roundtrips[1].gross == 240.0    # 60 * (10400-10000)/100
    assert "S" not in led.positions           # book is flat


def test_ledger_accounts_shorts_and_cover():
    led = PaperLedger(capital=100_000.0, charge=_ZeroCharge())
    # Open a short by selling with no position.
    led.on_fill(_fill("S", "SELL", 50, 10_000))
    assert led.positions["S"] == -50
    assert led.entry_px["S"] == 10_000
    assert led.roundtrips == []                 # nothing closed yet
    assert led.equity == 100_000.0

    # Cover 50 at a lower price -> profit of 50 * 100 paise = Rs 50.
    led.on_fill(_fill("S", SideBuy, 50, 9_900))
    assert len(led.roundtrips) == 1
    assert led.roundtrips[0].gross == 50.0
    assert "S" not in led.positions
    assert led.equity == pytest.approx(100_050.0)


def test_ledger_weights_short_average_and_partial_cover():
    led = PaperLedger(capital=100_000.0, charge=_ZeroCharge())
    led.on_fill(_fill("S", "SELL", 50, 10_000))
    led.on_fill(_fill("S", "SELL", 50, 9_800))
    assert led.positions["S"] == -100
    assert led.entry_px["S"] == 9_900           # weighted short basis

    # Partial cover of 40 at 10_000 -> loss = 40 * (9900-10000)/100 = -40.
    led.on_fill(_fill("S", SideBuy, 40, 10_000))
    assert len(led.roundtrips) == 1
    assert led.roundtrips[0].gross == -40.0
    assert led.positions["S"] == -60
    assert led.entry_px["S"] == 9_900


# --------------------------------------------------------------------------
# MockBroker / IBroker (DIP/ISP + SRP)
# --------------------------------------------------------------------------
def test_mock_broker_conforms_to_ibroker():
    b = MockBroker()
    assert isinstance(b, IBroker)            # structural conformance
    assert b.profile == LatencyProfile(1500, 500, 42, 0.95)


def test_mock_broker_rejects_unknown_price_and_fills_after_set_price():
    b = MockBroker()
    o = Order(symbol="S", strategy="p", side=SideBuy, order_type="MARKET",
              quantity=10, created_us=1)
    assert b.place(o) is False
    assert o.status == "REJECTED"

    fills = []
    b.on_fill(fills.append)
    b.set_price("S", 10_000)
    o2 = Order(symbol="S", strategy="p", side=SideBuy, order_type="MARKET",
               quantity=10, created_us=2)
    assert b.place(o2) is True
    assert o2.status == "FILLED"
    assert len(fills) == 1
    assert fills[0].price_paise == 10_000


# --------------------------------------------------------------------------
# PaperEngine (SRP: composition + snapshot)
# --------------------------------------------------------------------------
def test_engine_replays_and_builds_snapshot():
    events = [
        {"ts": 1, "symbol": "S", "mid": 100},
        {"ts": 2, "symbol": "S", "mid": 101},
        {"ts": 3, "symbol": "S", "mid": 102},
    ]
    broker = MockBroker()
    led = PaperLedger(1_000_000.0, charge=_ZeroCharge())
    broker.on_fill(led.on_fill)
    strat = DriftStrategy(lookback=2, entry_th=0.6, qty=10)
    engine = PaperEngine(events, broker, led, strat, sleep_ms=0.0)
    engine.run()

    snap = engine.snapshot()
    assert snap["market_open"] is True
    assert snap["strategies"][0]["name"] == "paper_drift"
    assert snap["equity"][0]["ts"] == 3       # last replayed tick
