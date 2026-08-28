# Live feed launcher — `arth livefeed start`. Builds the exchange adapters
# from config/feeds/live.json and streams normalized NDJSON to --out.
from __future__ import annotations

import json
import os
import sys
from pathlib import Path


def resolve_root() -> Path:
    root = os.environ.get("ARTH_ROOT")
    if root:
        return Path(root)
    return Path(__file__).resolve().parents[2]


def make_sources(root: Path, config: dict):
    from datafeed.bse import BSESource
    from datafeed.nse import NSESource

    adapters = {}
    for ex, spec in config["sources"].items():
        if spec["kind"] == "bse":
            adapters[ex] = BSESource(spec["quote"], spec["search"],
                                     config["bse_codes"])
        elif spec["kind"] == "nse":
            adapters[ex] = NSESource(spec["quote"], spec["bootstrap"],
                                     spec["warm"])
    return adapters


def main(argv: list[str]) -> int:
    import argparse

    root = resolve_root()
    sys.path.insert(0, str(root / "python"))

    ap = argparse.ArgumentParser(prog="livefeed")
    ap.add_argument("--exchanges", default=os.environ.get("ARTH_EXCHANGES", "BSE"),
                    help="comma list of exchanges (NSE,BSE)")
    ap.add_argument("--symbols", default=None,
                    help="comma list (default: momentum_v3 strategy set)")
    ap.add_argument("--out", default=str(root / "data/live/feed.ndjson"))
    ap.add_argument("--interval", type=float, default=None,
                    help="poll seconds (default: config/feeds/live.json)")
    ap.add_argument("--check", action="store_true",
                    help="one poll per exchange, print, exit — no daemon")
    args, _ = ap.parse_known_args(argv)

    config = json.loads((root / "config/feeds/live.json").read_text())
    adapters = make_sources(root, config)
    interval = args.interval or config.get("interval_s", 3)

    if args.symbols:
        symbols = [s.strip() for s in args.symbols.split(",") if s.strip()]
    else:
        strat = root / "config/strategies/momentum_v3.json"
        cfg = json.loads(strat.read_text())
        symbols = cfg["strategy"]["symbols"]

    exchanges = [e.strip().upper() for e in args.exchanges.split(",") if e.strip()]
    sources = {ex: symbols for ex in exchanges if ex in adapters}
    if not sources:
        print(f"livefeed: no known exchange in {args.exchanges} "
              f"(known: {sorted(adapters)})", file=sys.stderr)
        return 1
    missing = [ex for ex in exchanges if ex not in adapters]
    if missing:
        print(f"livefeed: ignoring unknown exchanges {missing}", file=sys.stderr)

    if args.check:
        from datafeed.core import dump_ndjson
        ok = 0
        for ex, syms in sources.items():
            try:
                ticks = adapters[ex].fetch(syms)
            except Exception as e:
                print(f"{ex}: FAIL {e}", file=sys.stderr)
                continue
            for sym, tick in sorted(ticks.items()):
                print(f"{ex} {sym}: {dump_ndjson(tick)}")
                ok += 1
            print(f"{ex}: {len(ticks)}/{len(syms)} symbols")
        return 0 if ok else 1

    from datafeed.core import FeedRunner
    out = Path(args.out)
    if out.parent != Path("."):
        out.parent.mkdir(parents=True, exist_ok=True)
    runner = FeedRunner(sources, symbols, str(out), interval)
    print(f"livefeed: {list(sources)} x {len(symbols)} syms -> {out} "
          f"(every {interval}s)")
    return runner.run(adapters)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))