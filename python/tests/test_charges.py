"""Tests for the research-layer cost model and data loader (no heavy deps)."""
from __future__ import annotations

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from research.data.charges import ChargeConfig


@pytest.fixture
def intraday(tmp_path):
    j = {
        "charge_model_version": "T",
        "instrument": "EQUITY_INTRADAY",
        "exchange": "NSE",
        "effective_from": "2026-04-01",
        "brokerage": {"type": "per_trade_min", "percentage": 0.0003, "flat_paise": 2000},
        "stt": {"buy": 0.0, "sell": 0.00025},
        "exchange_transaction": {"percentage": 0.0000307},
        "sebi_fee": {"per_crore_paise": 1000},
        "stamp_duty": {"buy": 0.00003, "sell": 0.0},
        "gst": {"rate": 0.18},
    }
    p = tmp_path / "charges.json"
    p.write_text(__import__("json").dumps(j))
    return ChargeConfig.load(p)


def test_buy_has_no_stt(intraday):
    c = intraday.leg_cost_paise("BUY", 100, 10000)
    assert c["stt"] == 0
    assert c["brokerage"] <= 2000


def test_sell_has_stt(intraday):
    c = intraday.leg_cost_paise("SELL", 100, 10000)
    assert c["stt"] > 0


def test_sebi_per_crore(intraday):
    # Rs 1 crore turnover -> Rs 10 -> 1000 paise
    c = intraday.leg_cost_paise("BUY", 10000, 100000)
    assert c["sebi"] == 1000


def test_roundtrip_positive_costs(intraday):
    rt = intraday.roundtrip_cost_paise(10000, 10000, 100)
    assert rt["total"] > 0


def test_roundtrip_zero_gross_zero_net_is_negative(intraday):
    # 100 shares buy=10000 sell=10000 -> net after costs < 0
    rt = intraday.roundtrip_cost_paise(10000, 10000, 100)
    assert rt["total"] > 0
