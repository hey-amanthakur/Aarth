# Offline tests for the live datafeed normalization (no network).
import json

from datafeed.core import (FeedRunner, FeedSink, Tick, dump_ndjson,
                           rupees_to_paise)
from datafeed.bse import BSESource
from datafeed.nse import NSESource, _levels

# Recorded BSE getScripHeaderData payload (TCS=532540, captured live 2026-08).
BSE_SAMPLE = {
    "CurrRate": {"LTP": "2344.00", "Chg": "+92.00"},
    "Cmpname": {"ShortN": "tcs"},
    "Header": {"PrevClose": "2252.00", "Open": "2265.15", "High": "2348.20",
               "Low": "2265.15", "LTP": "2344.00", "Category": "Listed"},
}

# Canonical NSE /api/quote-equity shape (structure from the public API).
NSE_SAMPLE = {
    "info": {"symbol": "RELIANCE"},
    "priceInfo": {"lastPrice": 2953.10, "totalTradedVolume": 1234567},
    "marketDeptOrderBook": {
        "bid": [{"price": 2953.05, "quantity": 120, "orders": 4},
                {"price": 2952.90, "quantity": 300, "orders": 7}],
        "ask": [{"price": 2953.20, "quantity": 95, "orders": 3},
                {"price": 2953.35, "quantity": 210, "orders": 6}],
    },
}


def _source():
    # Never hits the network: fetch() is monkeypatched to resolve from the
    # bundled map only and translate the recorded payload into a Tick.
    pass


class _FakeBSE(BSESource):
    def fetch(self, symbols):
        from datafeed.core import Tick
        from unittest.mock import MagicMock
        self.session = MagicMock()
        r = MagicMock()
        r.json.return_value = BSE_SAMPLE
        r.raise_for_status = lambda: None
        self.session.get.return_value = r
        return super().fetch(symbols)


class _FakeNSE(NSESource):
    def _bootstrap(self):
        self.ready = True

    def fetch(self, symbols):
        import time as _t
        from datafeed.core import Tick
        from unittest.mock import MagicMock
        self.session = MagicMock()
        r = MagicMock()
        r.json.return_value = NSE_SAMPLE
        r.raise_for_status = lambda: None
        self.session.get.return_value = r
        return super().fetch(symbols)


def test_rupees_to_paise():
    assert rupees_to_paise("2344.00") == 234400
    assert rupees_to_paise(100.5) == 10050
    assert rupees_to_paise("junk") == 0


def test_bse_normalization():
    src = _FakeBSE("http://q", "http://s", {"TCS": 532540})
    ticks = src.fetch(["TCS"])
    t = ticks["TCS"]
    assert t.price_paise == 234400
    assert t.exchange == "BSE"
    assert t.bid == [(234400, 1)] and t.ask == [(234400, 1)]


def test_nse_normalization():
    src = _FakeNSE("q", "b", "w")
    ticks = src.fetch(["RELIANCE"])
    t = ticks["RELIANCE"]
    assert t.exchange == "NSE"
    assert t.price_paise == rupees_to_paise("2953.10")
    assert t.bid[0][0] == rupees_to_paise("2953.05")
    assert t.ask[0][0] == rupees_to_paise("2953.20")
    assert t.qty == 1234567


def test_nse_levels_filter_zero():
    rows = [{"price": "0", "quantity": 5}, {"price": 100, "quantity": 7}]
    assert _levels(rows) == [(10000, 7)]


def test_ndjson_contract_keys():
    t = Tick(symbol="RELIANCE", exchange="BSE", price_paise=234400,
             ts_ms=1700000000000, bid=[(234400, 1)], ask=[(234400, 1)])
    row = json.loads(dump_ndjson(t))
    # Subset consumed by python/api/run_paper.py::load_market.
    assert row["ts"] == 1700000000000
    assert row["sym"] == "RELIANCE"
    assert row["p"] == 234400
    assert row["b"][0] == [234400, 1]


def test_runner_dedupes_unchanged_quotes(tmp_path):
    out = tmp_path / "feed.ndjson"
    import datafeed.core as core
    from time import time as _now

    class Static:
        def fetch(self, syms):
            return {s: Tick(symbol=s, exchange="BSE", price_paise=10000,
                            ts_ms=int(_now() * 1000)) for s in syms}

    polls = {"n": 0}
    real_sleep = core.time.sleep

    def fake_sleep(_):
        polls["n"] += 1
        if polls["n"] >= 3:
            raise KeyboardInterrupt

    core.time.sleep = fake_sleep
    try:
        runner = FeedRunner({"BSE": ["X"]}, ["X"], str(out), interval_s=0.05)
        runner.run({"BSE": Static()})
    finally:
        core.time.sleep = real_sleep

    lines = [l for l in out.read_text().splitlines() if l.startswith("{")]
    # Same price every poll -> 3 polls produce 1 data line (deduped), 3 #hb.
    assert len(lines) == 1
    assert all(json.loads(l)["p"] == 10000 for l in lines)