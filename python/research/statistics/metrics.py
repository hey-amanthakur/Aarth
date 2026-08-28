"""Statistical/quantitative helpers: returns, ratios, confidence, walks."""
from __future__ import annotations

import numpy as np
import pandas as pd


def sharpe(returns: np.ndarray, periods_per_year: float = 252.0) -> float:
    r = np.asarray(returns, dtype=float)
    if len(r) < 2 or r.std() == 0:
        return 0.0
    return float(r.mean() / r.std() * np.sqrt(periods_per_year))


def sortino(returns: np.ndarray, periods_per_year: float = 252.0) -> float:
    r = np.asarray(returns, dtype=float)
    downside = r[r < 0]
    if len(r) < 2 or len(downside) == 0 or downside.std() == 0:
        return 0.0
    return float(r.mean() / downside.std() * np.sqrt(periods_per_year))


def max_drawdown(cum: np.ndarray) -> float:
    peak = np.maximum.accumulate(cum)
    dd = np.divide(cum - peak, peak, out=np.zeros_like(cum, dtype=float), where=peak > 0)
    return float(np.abs(dd.min()))


def profit_factor(gross_wins: float, gross_losses: float) -> float:
    if gross_losses <= 0:
        return float("inf") if gross_wins > 0 else 0.0
    return gross_wins / gross_losses


def cagr(cum_equity: np.ndarray, years: float) -> float:
    if years <= 0 or cum_equity[0] <= 0:
        return 0.0
    return float((cum_equity[-1] / cum_equity[0]) ** (1.0 / years) - 1.0)


def tstatistic(returns: np.ndarray) -> float:
    r = np.asarray(returns, dtype=float)
    n = len(r)
    if n < 2:
        return 0.0
    mean = r.mean()
    sd = r.std(ddof=1)
    if sd == 0:
        return 0.0
    return float(mean / sd * np.sqrt(n))


def conf_interval_trade_edge(gross_edges: np.ndarray, costs: np.ndarray,
                             alpha: float = 0.05) -> dict:
    """95% CI for the net per-trade edge distribution."""
    net = np.asarray(gross_edges, dtype=float) - np.asarray(costs, dtype=float)
    n = len(net)
    if n < 2:
        return {"mean": float(net.mean()) if n else 0.0, "ci_low": 0.0,
                "ci_high": 0.0, "n": n, "significant": False}
    mean = net.mean()
    sd = net.std(ddof=1)
    z = 1.96
    half = z * sd / np.sqrt(n)
    significant = bool(mean - half > 0)  # lower CI above 0
    return {"mean": float(mean), "ci_low": float(mean - half),
            "ci_high": float(mean + half), "n": n, "significant": significant}


def geometric_bootstrap_equity(net_trade_pnls: np.ndarray, n_boot: int = 1000,
                               seed: int = 1) -> np.ndarray:
    """Monte Carlo equity curves from randomised trade order (block/reorder bootstrap)."""
    rng = np.random.default_rng(seed)
    net = np.asarray(net_trade_pnls, dtype=float)
    curves = np.empty((n_boot, len(net)))
    for i in range(n_boot):
        curves[i] = np.cumsum(rng.permutation(net))
    return curves


def mdd_distribution(curves: np.ndarray) -> dict:
    """Percentiles of max drawdown across simulated equity curves."""
    mdd = np.array([max_drawdown(c) for c in curves])
    return {pct: float(np.percentile(mdd, pct)) for pct in (5, 50, 95)}
