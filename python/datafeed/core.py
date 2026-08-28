# Live market-data tap: normalize NSE/BSE quotes into the platform NDJSON
# contract consumed by the paper tier.
#
#   {"ts": <epoch_ms>, "sym": "RELIANCE", "ex": "NSE",
#    "b": [[px, qty], ...], "a": [[px, qty], ...], "p": px, "pq": qty}
#
# Prices are integer paise. The engine's authoritative price is the trade
# print `p`; when only a book is present it falls back to the mid.
from __future__ import annotations

import json
import time
from dataclasses import dataclass


@dataclass
class Tick:
    symbol: str
    exchange: str
    price_paise: int
    ts_ms: int
    bid: list[tuple[int, int]] | None = None
    ask: list[tuple[int, int]] | None = None
    qty: int = 0

    def to_row(self) -> dict:
        row = {"ts": self.ts_ms, "sym": self.symbol, "ex": self.exchange,
               "p": self.price_paise, "pq": self.qty}
        if self.bid:
            row["b"] = self.bid
        if self.ask:
            row["a"] = self.ask
        return row


def rupees_to_paise(value) -> int:
    """Round a rupee value (str or float) to integer paise, the platform unit."""
    try:
        return int(round(float(value) * 100))
    except (TypeError, ValueError):
        return 0


def dump_ndjson(tick: Tick) -> str:
    return json.dumps(tick.to_row(), separators=(",", ":"), sort_keys=True)


class FeedSink:
    """Append-only NDJSON writer. Non-'{' lines (heartbeats, comments) are
    transparent to the MD parser."""

    def __init__(self, path: str):
        self.path = path
        self._fh = open(path, "a", encoding="utf-8")
        self.lines = 0

    def write(self, tick: Tick) -> None:
        self._fh.write(dump_ndjson(tick) + "\n")
        self._fh.flush()
        self.lines += 1

    def heartbeat(self) -> None:
        self._fh.write(f"# hb {int(time.time() * 1000)}\n")
        self._fh.flush()

    def close(self) -> None:
        self._fh.close()


class FeedRunner:
    """Poll adapters on a fixed cadence, dedupe unchanged quotes, append
    changed ticks to the sink. Stops on SIGTERM/SIGINT."""

    def __init__(self, sources: dict, symbols: list[str], out: str,
                 interval_s: float = 3.0):
        self.sources = sources  # {exchange: [symbols]}
        self.symbols = symbols
        self.out = out
        self.interval_s = interval_s
        self._last: dict[tuple[str, str], int] = {}

    def run(self, adapters: dict) -> int:
        import signal

        stop = {"flag": False}

        def on_signal(*_):
            stop["flag"] = True

        signal.signal(signal.SIGTERM, on_signal)
        signal.signal(signal.SIGINT, on_signal)

        sink = FeedSink(self.out)
        ticks = skipped = errors = 0
        try:
            while not stop["flag"]:
                changed = False
                for ex, syms in self.sources.items():
                    adapter = adapters.get(ex)
                    if adapter is None:
                        continue
                    try:
                        quotes = adapter.fetch(syms)
                    except Exception:
                        errors += 1
                        continue
                    for sym, tick in quotes.items():
                        key = (ex, sym)
                        if self._last.get(key) == tick.price_paise:
                            skipped += 1
                            continue
                        sink.write(tick)
                        self._last[key] = tick.price_paise
                        ticks += 1
                        changed = True
                if changed and not stop["flag"]:
                    sink.heartbeat()
                time.sleep(self.interval_s)
        except KeyboardInterrupt:
            pass  # SIGINT handler sets stop; KeyboardInterrupt as backstop
        finally:
            sink.close()
        print(f"livefeed: stopped after {ticks} ticks, {skipped} deduped, "
              f"{errors} poll errors ({self.out})")
        return 0