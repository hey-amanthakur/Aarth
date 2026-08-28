"""Validation: walk-forward splits and out-of-sample reporting."""
from __future__ import annotations

import numpy as np
import pandas as pd


def walk_forward_splits(ts: np.ndarray, train_span: int,
                        test_span: int, step: int) -> list[tuple[slice, slice]]:
    """Yield (train_idx, test_idx) slices for a walk-forward scheme.

    ts must be sorted, unique timestamps (e.g. day starts/bars).
    """
    n = len(ts)
    splits = []
    i = train_span
    while i + test_span <= n:
        train = slice(i - train_span, i)
        test = slice(i, i + test_span)
        splits.append((train, test))
        i += step
    return splits


def split_by_days(df: pd.DataFrame, train_days: int, test_days: int,
                  step_days: int, day_col: str = "ts") -> list[tuple[pd.DataFrame, pd.DataFrame]]:
    """Walk-forward split on a day-keyed frame (ts is microseconds)."""
    days = np.unique(df[day_col] // 86400000000)

    splits = []
    i = train_days
    while i + test_days <= len(days):
        train_days_sel = days[i - train_days:i]
        test_days_sel = days[i:i + test_days]
        train = df[df[day_col] // 86400000000].isin(train_days_sel) if False else \
            df[np.isin(df[day_col] // 86400000000, train_days_sel)]
        test = df[np.isin(df[day_col] // 86400000000, test_days_sel)]
        splits.append((train, test))
        i += step_days
    return splits


def report_oos_sample(splits_results: list[dict]) -> pd.DataFrame:
    """Collapse per-fold out-of-sample results into a tidy table."""
    return pd.DataFrame(splits_results)
