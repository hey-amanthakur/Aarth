"""Indian transaction-cost model in Python, mirroring the C++ ChargeConfig.

Enables research-side Monte Carlo / simulation to pre-screen strategies with the
same economics as the C++ execution core.
"""
from __future__ import annotations

import json
from dataclasses import dataclass
from pathlib import Path


def rnd(x: float) -> int:
    """Round a non-negative value to the nearest integer (half away from zero),
    matching the C++ core's llround in paise."""
    return int(x + 0.5)


@dataclass
class ChargeConfig:
    instrument: str
    exchange: str
    effective_from: str
    brokerage_type: str = "per_trade_min"
    brokerage_pct: float = 0.0
    brokerage_flat_paise: int = 0
    stt_buy_pct: float = 0.0
    stt_sell_pct: float = 0.0
    exchange_txn_pct: float = 0.0
    sebi_per_crore_paise: int = 0
    stamp_buy_pct: float = 0.0
    stamp_sell_pct: float = 0.0
    gst_rate: float = 0.0

    @classmethod
    def load(cls, path: str | Path) -> "ChargeConfig":
        p = Path(path)
        with p.open() as fh:
            j = json.load(fh)
        b = j.get("brokerage", {})
        return cls(
            instrument=j["instrument"],
            exchange=j["exchange"],
            effective_from=j["effective_from"],
            brokerage_type=b.get("type", "none"),
            brokerage_pct=b.get("percentage", 0.0),
            brokerage_flat_paise=b.get("flat_paise", 0),
            stt_buy_pct=j["stt"].get("buy", 0.0),
            stt_sell_pct=j["stt"].get("sell", 0.0),
            exchange_txn_pct=j["exchange_transaction"].get("percentage", 0.0),
            sebi_per_crore_paise=j["sebi_fee"].get("per_crore_paise", 0),
            stamp_buy_pct=j["stamp_duty"].get("buy", 0.0),
            stamp_sell_pct=j["stamp_duty"].get("sell", 0.0),
            gst_rate=j["gst"].get("rate", 0.0),
        )

    def leg_cost_paise(self, side: str, quantity: int, price_paise: int) -> dict:
        turnover = quantity * price_paise
        c = {"brokerage": 0, "stt": 0, "exchange": 0, "sebi": 0,
             "stamp": 0, "gst": 0}
        if self.brokerage_type == "per_trade_min":
            pct = rnd(turnover * self.brokerage_pct)
            c["brokerage"] = min(pct, self.brokerage_flat_paise)
        elif self.brokerage_type == "percentage":
            c["brokerage"] = rnd(turnover * self.brokerage_pct)
        elif self.brokerage_type == "flat":
            c["brokerage"] = self.brokerage_flat_paise

        stt_rate = self.stt_sell_pct if side == "SELL" else self.stt_buy_pct
        c["stt"] = rnd(turnover * stt_rate)
        c["exchange"] = rnd(turnover * self.exchange_txn_pct)
        c["sebi"] = rnd((turnover / 100.0 / 1e7) * self.sebi_per_crore_paise)
        stamp_rate = self.stamp_buy_pct if side == "BUY" else self.stamp_sell_pct
        c["stamp"] = rnd(turnover * stamp_rate)
        c["gst"] = rnd((c["brokerage"] + c["exchange"] + c["sebi"]) * self.gst_rate)
        c["total"] = sum(c[k] for k in ("brokerage", "stt", "exchange",
                                        "sebi", "stamp", "gst"))
        return c

    def roundtrip_cost_paise(self, entry_price_paise: int, exit_price_paise: int,
                             quantity: int) -> dict:
        buy = self.leg_cost_paise("BUY", quantity, entry_price_paise)
        sell = self.leg_cost_paise("SELL", quantity, exit_price_paise)
        combined = {}
        for k in ("brokerage", "stt", "exchange", "sebi", "stamp", "gst"):
            combined[k] = buy[k] + sell[k]
        combined["total"] = buy["total"] + sell["total"]
        return combined
