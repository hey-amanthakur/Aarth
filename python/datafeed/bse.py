# BSE adapter — polls the public quote endpoint of BSE (verified reachable
# from non-India networks, 2026-08). BSE exposes LTP/OHLC but no free order
# book; the tap emits the trade print and a synthetic ±0 mid-book so the
# platform's mid fallback stays well-defined.
from __future__ import annotations

import time

import requests

from .core import Tick, rupees_to_paise

UA = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
      "Chrome/134.0.0.0 Safari/537.36")


class BSESource:
    kind = "bse"

    def __init__(self, endpoint: str, search: str, codes: dict[str, int],
                 timeout: float = 8.0):
        self.session = requests.Session()
        self.session.headers.update({
            "User-Agent": UA,
            "Accept": "application/json, text/plain, */*",
            "Accept-Language": "en-US,en;q=0.5",
            "Origin": "https://www.bseindia.com/",
            "Referer": "https://www.bseindia.com/",
        })
        self.endpoint = endpoint
        self.search = search
        self.codes = dict(codes)
        self.timeout = timeout

    def resolve(self, symbol: str) -> int | None:
        """BSE scripcode for a symbol: bundled map first, live search fallback."""
        if symbol in self.codes:
            return self.codes[symbol]
        try:
            r = self.session.get(self.search,
                                 params={"Type": "SS", "text": symbol},
                                 timeout=self.timeout)
            r.raise_for_status()
            for row in r.json():
                code = row.get("Scripcd") or row.get("scripcode")
                if code:
                    return int(code)
        except Exception:
            pass
        return None

    def fetch(self, symbols: list[str]) -> dict[str, Tick]:
        ticks: dict[str, Tick] = {}
        ts = int(time.time() * 1000)
        for sym in symbols:
            code = self.codes.get(sym)
            if code is None:
                code = self.resolve(sym)
                if code is None:
                    continue
                self.codes[sym] = code
            try:
                r = self.session.get(self.endpoint,
                                     params={"scripcode": code},
                                     timeout=self.timeout)
                r.raise_for_status()
                header = r.json().get("Header", {})
                ltp = rupees_to_paise(header.get("LTP"))
                if ltp <= 0:
                    continue
                ticks[sym] = Tick(symbol=sym, exchange="BSE", price_paise=ltp,
                                  ts_ms=ts, bid=[(ltp, 1)], ask=[(ltp, 1)],
                                  qty=0)
            except Exception:
                continue
        return ticks