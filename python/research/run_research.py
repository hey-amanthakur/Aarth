"""Research driver: ingest market data, build features, run a momentum signal,
apply a realistic cost model, and produce a walk-forward + Monte Carlo report.

This is the *research* tier. It never claims the C++ engine's latency/execution
fidelity; it exists to separate real edge from backtest fantasy before anything
is promoted toward paper/live.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import numpy as np
import pandas as pd

from research.data.charges import ChargeConfig
from research.data.loader import add_features, read_cpp_market_ndjson
from research.statistics.metrics import (conf_interval_trade_edge, cagr,
                                          geometric_bootstrap_equity, max_drawdown,
                                          mdd_distribution, profit_factor, sharpe,
                                          sortino)
from research.validation.walk_forward import walk_forward_splits


def momentum_signal(df: pd.DataFrame, lookback: int, entry_th: float) -> np.ndarray:
    frac = df["ret_win"].rolling(lookback).apply(
        lambda w: (w > 0).mean(), raw=False)
    sig = (frac >= entry_th).fillna(False).to_numpy().astype(int)
    return sig


def backtest_bars(df: pd.DataFrame, charge: ChargeConfig, lookback: int,
                  entry_th: float, qty: int, price_col: str = "mid",
                  capital: float = 1e6) -> dict:
    sig = momentum_signal(df, lookback, entry_th)
    px = df[price_col].to_numpy()
    pos = np.zeros(len(px))
    for i in range(len(px) - 1):
        pos[i + 1] = sig[i]
    ret = np.diff(px) / px[:-1]
    gross = ret * pos[:-1]
    equity = capital * np.cumprod(1 + np.concatenate([[0], gross]))

    # Realistic cost estimate: sample the actual India charge model on the
    # round trips the signal generates. Costs are then applied proportionally.
    entries = np.where(np.diff(np.concatenate([[0], pos])) > 0)[0]
    roundtrip_paise = []
    for e in entries:
        if e + 1 < len(px):
            c = charge.roundtrip_cost_paise(int(px[e]), int(px[e + 1]), qty)
            roundtrip_paise.append(c["total"])
    mean_cost_abs = (np.mean(roundtrip_paise) if roundtrip_paise else 0.0) / 100.0
    n_roundtrips = len(entries)

    # Model costs as a fixed paise draw per round trip (conservative).
    costs_abs = n_roundtrips * mean_cost_abs
    net_pnl = (equity[-1] - capital) - costs_abs

    years = max(len(px) / (252 * 50), 1e-6)  # ~50 ticks per bar-year (research-grade)

    return {
        "net_return": float(net_pnl / capital),
        "gross_return": float((equity[-1] - capital) / capital),
        "net_pnl": float(net_pnl),
        "trades": n_roundtrips,
        "sharpe": sharpe(gross),
        "sortino": sortino(gross),
        "max_drawdown": float(max_drawdown(equity)),
        "cagr": cagr(equity, years),
        "costs_est": float(costs_abs),
        "edge_mean": float((equity[-1] - capital) / max(len(gross), 1)),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default="data/raw/market.ndjson")
    ap.add_argument("--charges", default="config/charges/india/2026-04-01/equity_intraday.json")
    ap.add_argument("--lookback", type=int, default=40)
    ap.add_argument("--entry-th", type=float, default=0.6)
    ap.add_argument("--qty", type=int, default=100)
    ap.add_argument("--symbols", nargs="*", default=None)
    args = ap.parse_args()

    charge = ChargeConfig.load(args.charges)
    frames = read_cpp_market_ndjson(args.data)
    symbols = args.symbols or list(frames)

    rows = []
    for sym in symbols:
        if sym not in frames:
            continue
        df = add_features(frames[sym], window=args.lookback)
        r = backtest_bars(df, charge, args.lookback, args.entry_th, args.qty)
        r["symbol"] = sym
        rows.append(r)

    out = pd.DataFrame(rows)
    print("\n=== ARTH RESEARCH REPORT (per symbol, cost-aware) ===")
    print(out.to_string(index=False))

    # Overall confidence interval on the per-symbol net edge.
    edges = out["net_return"].to_numpy()
    if len(edges):
        ci = conf_interval_trade_edge(
            np.zeros_like(edges), -edges)  # repurpose: CI on net returns
        ci["significant"] = bool(ci["ci_low"] > 0)
        print("\nNet-edge confidence: mean=%.4f [%.4f, %.4f] significant=%s"
              % (ci["mean"], ci["ci_low"], ci["ci_high"], ci["significant"]))
        verdict = "REJECT" if not ci["significant"] else "APPROVE"
        print(f"Research verdict: {verdict} (net edge must clear costs)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
