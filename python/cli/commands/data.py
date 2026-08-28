# arth data generate | data info
from __future__ import annotations

import json

from .. import util

NAME = "data"
HELP = "Generate or inspect the synthetic market feed"


def add_args(p) -> None:
    sub = p.add_subparsers(dest="action", metavar="generate|info", required=True)

    gen = sub.add_parser("generate", help="generate a synthetic NDJSON feed")
    gen.add_argument("--out", default=None,
                     help="dest path (default: data/raw/market.ndjson)")
    gen.add_argument("--days", type=int, default=None,
                     help=f"trading days (default: {util.env_or(None, 'ARTH_DAYS', 1)})")
    gen.add_argument("--ticks", type=int, default=None,
                     help=f"ticks per symbol per day (default: {util.env_or(None, 'ARTH_TICKS', 300)})")
    gen.add_argument("--seed", type=int, default=None,
                     help=f"RNG seed (default: {util.env_or(None, 'ARTH_SEED', 42)})")
    gen.set_defaults(func=_generate)

    info = sub.add_parser("info", help="summarize an existing feed")
    info.add_argument("--data", default=None,
                      help="path to NDJSON feed")
    info.add_argument("--json", action="store_true")
    info.set_defaults(func=_info)


def _generate(args) -> int:
    out = util.env_or(args.out, "ARTH_OUT", str(util.from_root("data/raw/market.ndjson")))
    days = util.env_or(args.days, "ARTH_DAYS", 1)
    ticks = util.env_or(args.ticks, "ARTH_TICKS", 300)
    seed = util.env_or(args.seed, "ARTH_SEED", 42)
    d = util.from_root("data", "raw")
    d.mkdir(parents=True, exist_ok=True)
    gen = util.from_root("cpp", "bin", "gen-market-data")
    util.ensure(gen, "market data generator not built — run `arth build`")
    util.run([str(gen), "--out", out, "--days", str(days),
              "--ticks", str(ticks), "--seed", str(seed)],
             verbose=args.verbose, quiet=args.quiet)
    if not util.quiet_on():
        print(f"generated -> {out} ({ticks} ticks {days}d seed={seed})")
    return util.EXIT_OK


def _info(args) -> int:
    path = util.env_or(args.data, "ARTH_DATA",
                       str(util.from_root("data/raw/market.ndjson")))
    try:
        fh = open(path)
    except FileNotFoundError:
        raise SystemExit(f"error: no feed at {path} — run `arth data generate`")
    rows = []
    symbols = {}
    prints = 0
    for line in fh:
        line = line.strip()
        if not line or not line.startswith("{"):
            continue
        rec = json.loads(line)
        rows.append(rec)
        symbols[rec.get("sym")] = symbols.get(rec.get("sym"), 0) + 1
        if "p" in rec:
            prints += 1
    fh.close()
    if not rows:
        raise SystemExit(f"error: {path} contains no NDJSON rows")

    info = {
        "path": path,
        "rows": len(rows),
        "symbols": sorted(symbols),
        "ticks_per_symbol": min(symbols.values()) if symbols else 0,
        "trade_prints": prints,
        "ts_first": rows[0].get("ts"),
        "ts_last": rows[-1].get("ts"),
    }
    if args.json:
        util.json_out(info)
    else:
        print(f"feed: {path}")
        print(f"  rows={info['rows']} symbols={len(info['symbols'])} "
              f"ticks/sym={info['ticks_per_symbol']} prints={info['trade_prints']}")
        print(f"  span {info['ts_first']} .. {info['ts_last']}")
        print(f"  symbols: {', '.join(info['symbols'])}")
    return util.EXIT_OK