# ARTH CLI command registry.
from __future__ import annotations

from . import (backtest, backup, build, config, dash, data, db, demo, doctor,
               kill, livefeed, paper, research, test, version)


def all() -> list:
    """Order defines help-tree order: platform health first, then run tiers,
    then ops."""
    return [
        doctor, version, build, test, data, research, backtest,
        paper, dash, livefeed, kill, db, backup, config, demo,
    ]