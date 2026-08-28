"""Optimization: parameter grid / walk-forward CV over bar data."""
from __future__ import annotations

import itertools

import numpy as np
import pandas as pd

from research.statistics.metrics import (cagr, max_drawdown, profit_factor,
                                          sharpe, sortino)


def evaluate_bars(df: pd.DataFrame, signal: np.ndarray, costs_per_trade: float,
                  qty: int = 1, capital: float = 1e6) -> dict:
    """Evaluate a long-only signal on a bar frame.

    signal[i] == 1 -> hold long after close[i], exit at next close.
    Returns gross/net metrics. Costs are applied per round-trip.
    """
    ret = df["mid"].pct_change().fillna(0.0).to_numpy()
    pos = np.zeros(len(ret))
    for i in range(len(ret) - 1):
        pos[i + 1] = 1 if signal[i] else 0
    gross_ret = ret * pos
    turnover = np.abs(np.diff(np.concatenate([[0], pos])))
    n_roundtrips = int(turnover.sum() / 2)

    equity = capital * np.cumprod(1 + gross_ret)
    gross_pnl = equity[-1] - capital
    total_cost = n_roundtrips * costs_per_trade
    net_pnl = gross_pnl - total_cost
    net_equity = equity - np.cumsum(turnover / 2 * costs_per_trade)

    years = len(ret) / 252.0 if len(ret) else 1.0
    daily = gross_ret
    return {
        "trades": n_roundtrips,
        "gross_pnl": gross_pnl,
        "costs": total_cost,
        "net_pnl": net_pnl,
        "sharpe": sharpe(daily),
        "sortino": sortino(daily),
        "cagr": cagr(equity, max(years, 1e-6)),
        "max_drawdown": max_drawdown(equity),
        "profit_factor": profit_factor(
            +max((ret * pos)[pos == 1].sum(), 0),
            -min((ret * pos)[pos == 1].sum(), 0)),
    }


def grid_search(frame_fn, params_grid: dict[str, list],
                metric: str = "net_pnl") -> list[dict]:
    """Simple parameter grid search; returns scored rows."""
    rows = []
    keys = list(params_grid)
    for combo in itertools.product(*(params_grid[k] for k in keys)):
        params = dict(zip(keys, combo))
        try:
            result = frame_fn(**params)
            row = {"params": params, metric: result[metric]}
            row.update(result)
            rows.append(row)
        except Exception:
            continue
    return sorted(rows, key=lambda r: r.get(metric, -1e18), reverse=True)
