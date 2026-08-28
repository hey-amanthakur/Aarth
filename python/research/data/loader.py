"""Market data ingestion and feature engineering for the research pipeline.

Reads the C++ simulator's NDJSON market format or any tick/bar source and
turns it into tidy DataFrames plus the microstructural features the strategies
consume (spread, imbalance, microprice, volatility, trade intensity).
"""
from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

import numpy as np
import pandas as pd


@dataclass
class BookFrame:
    """A single-level (or aggregated) order-book snapshot series."""
    ts: np.ndarray            # microsecond timestamps
    symbol: str
    bid: np.ndarray           # best bid price (paise)
    ask: np.ndarray           # best ask price (paise)
    bid_qty: np.ndarray
    ask_qty: np.ndarray
    trades: pd.DataFrame = field(default_factory=lambda: pd.DataFrame(
        columns=["ts", "price", "qty"]))

    @property
    def mid(self) -> np.ndarray:
        return (self.bid + self.ask) // 2

    @property
    def spread(self) -> np.ndarray:
        return self.ask - self.bid

    def imbalance(self) -> np.ndarray:
        total = self.bid_qty + self.ask_qty
        return np.divide(self.bid_qty - self.ask_qty, total,
                         out=np.zeros_like(self.bid_qty, dtype=float),
                         where=total > 0)


def read_cpp_market_ndjson(path: str | Path) -> dict[str, BookFrame]:
    """Parse the C++ generator/simulator NDJSON file into per-symbol frames."""
    path = Path(path)
    by_sym: dict[str, dict] = {}

    with path.open() as fh:
        for line in fh:
            line = line.strip()
            if not line or line[0] != "{":
                continue
            rec = json.loads(line)
            sym = rec["sym"]
            if sym not in by_sym:
                by_sym[sym] = {"ts": [], "bid": [], "ask": [],
                               "bid_qty": [], "ask_qty": [],
                               "tr": {"ts": [], "price": [], "qty": []}}
            bucket = by_sym[sym]
            bucket["ts"].append(rec["ts"])
            bucket["bid"].append(rec["b"][0][0])
            bucket["ask"].append(rec["a"][0][0])
            bucket["bid_qty"].append(rec["b"][0][1])
            bucket["ask_qty"].append(rec["a"][0][1])
            if "p" in rec:
                bucket["tr"]["ts"].append(rec["ts"])
                bucket["tr"]["price"].append(rec["p"])
                bucket["tr"]["qty"].append(rec["pq"])

    frames: dict[str, BookFrame] = {}
    for sym, b in by_sym.items():
        trades = pd.DataFrame(b["tr"])
        frames[sym] = BookFrame(
            ts=np.asarray(b["ts"], dtype=np.int64),
            symbol=sym,
            bid=np.asarray(b["bid"], dtype=np.int64),
            ask=np.asarray(b["ask"], dtype=np.int64),
            bid_qty=np.asarray(b["bid_qty"], dtype=np.int64),
            ask_qty=np.asarray(b["ask_qty"], dtype=np.int64),
            trades=trades,
        )
    return frames


def add_features(frame: BookFrame, window: int = 40) -> pd.DataFrame:
    """Build a feature table for one symbol's snapshot series."""
    df = pd.DataFrame({
        "ts": frame.ts,
        "bid": frame.bid,
        "ask": frame.ask,
        "mid": frame.mid.astype(np.int64),
        "spread": frame.spread,
        "imbalance": frame.imbalance(),
    })
    mid = df["mid"].astype(float)
    df["ret"] = mid.pct_change().fillna(0.0)
    df["ret_win"] = df["ret"].ewm(span=window, adjust=False).mean()
    df["vol"] = df["ret"].rolling(window).std().fillna(0.0)
    df["microprice"] = df["imbalance"].shift().fillna(0.0).mul(df["spread"] / 2) + df["mid"]
    return df


def resample_ohlc(frame: BookFrame, rule: str = "5min", tz: str | None = None) -> pd.DataFrame:
    """Resample a book frame into OHLCV bars (us timestamps -> UTC index)."""
    df = pd.DataFrame({"ts": frame.ts, "mid": frame.mid.astype(float),
                       "vol": frame.imbalance().astype(float)})
    df["dt"] = pd.to_datetime(df["ts"], unit="us", utc=True)
    df = df.set_index("dt").sort_index()
    ohlc = df["mid"].resample(rule).ohlc()
    ohlc["volume_imb"] = df["vol"].resample(rule).mean()
    if tz:
        ohlc.index = ohlc.index.tz_convert(tz)
    return ohlc.dropna()
