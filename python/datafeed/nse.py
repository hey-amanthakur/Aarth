# NSE adapter — polls the unofficial public quote API of nseindia.com.
#
# NSE gates the API behind a browser-like session: a first GET to the portal
# seeds cookies, a warm-up index call upgrades the token, then quotes flow on
# /api/quote-equity. NOTE: nseindia.com blocks foreign egress; run from India.
from __future__ import annotations

import time

import requests

from .core import Tick, rupees_to_paise

UA = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
      "Chrome/134.0.0.0 Safari/537.36")


def _paise(value) -> int:
    return rupees_to_paise(value)


def _levels(rows) -> list[tuple[int, int]]:
    out = []
    for row in rows or []:
        px = _paise(row.get("price"))
        qty = int(row.get("quantity") or 0)
        if px > 0:
            out.append((px, qty))
    return out


class NSESource:
    kind = "nse"

    def __init__(self, quote: str, bootstrap: str, warm: str,
                 timeout: float = 12.0):
        self.session = requests.Session()
        self.session.headers.update({
            "User-Agent": UA,
            "Accept": "*/*",
            "Accept-Language": "en-US,en;q=0.9",
            "Accept-Encoding": "gzip, deflate, br",
            "Referer": "https://www.nseindia.com/",
        })
        self.quote_url = quote
        self.bootstrap = bootstrap
        self.warm = warm
        self.timeout = timeout
        self.ready = False

    def _bootstrap(self) -> None:
        if self.ready:
            return
        self.session.get(self.bootstrap, timeout=self.timeout)  # seeds cookies
        try:
            self.session.get(self.warm, timeout=self.timeout)   # token warm-up
        except Exception:
            pass  # the token upgrade is best-effort
        self.session.headers["X-Requested-With"] = "XMLHttpRequest"
        self.ready = True

    def fetch(self, symbols: list[str]) -> dict[str, Tick]:
        self._bootstrap()
        ticks: dict[str, Tick] = {}
        ts = int(time.time() * 1000)
        for sym in symbols:
            try:
                r = self.session.get(self.quote_url,
                                     params={"symbol": sym},
                                     timeout=self.timeout)
                r.raise_for_status()
                q = r.json()
                pinfo = q.get("priceInfo", {})
                ltp = _paise(pinfo.get("lastPrice"))
                if ltp <= 0:
                    continue
                depth = q.get("marketDeptOrderBook", {})
                bid = _levels(depth.get("bid"))
                ask = _levels(depth.get("ask"))
                vol = int(pinfo.get("totalTradedVolume") or 0)
                ticks[sym] = Tick(symbol=sym, exchange="NSE", price_paise=ltp,
                                  ts_ms=ts, bid=bid or [(ltp, 0)],
                                  ask=ask or [(ltp, 0)], qty=vol)
            except Exception:
                continue
        return ticks