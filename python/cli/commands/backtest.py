# arth backtest — C++ cost-aware engine backtest (flags mirror cpp/bin/backtest).
from __future__ import annotations

import json
import time

from .. import util

NAME = "backtest"
HELP = "Cost-aware engine backtest; artifacts land in --out"


def add_args(p) -> None:
    d = lambda rel: str(util.from_root(rel))  # noqa: E731
    p.add_argument("--data", default=None,
                   help="NDJSON feed (default: $ARTH_DATA or data/raw/market.ndjson)")
    p.add_argument("--strategy", default=None,
                   help=f"strategy config (default: $ARTH_STRATEGY or {d('config/strategies/momentum_v3.json')})")
    p.add_argument("--charges", default=None,
                   help=f"charges config (default: $ARTH_CHARGES or {d('config/charges/india/2026-04-01/equity_intraday.json')})")
    p.add_argument("--risk", default=None,
                   help=f"risk config (default: $ARTH_RISK or {d('config/risk/risk.json')})")
    p.add_argument("--out", default=None,
                   help=f"output dir (default: $ARTH_OUT or data/backtests/run_<timestamp>)")
    p.add_argument("--capital", type=int, default=None, help="initial capital (paise)")
    p.add_argument("--tax", type=float, default=None, help="tax provision rate")
    p.add_argument("--buffer", type=int, default=None, help="risk buffer (paise)")
    p.add_argument("--latency-base-us", type=int, default=None)
    p.add_argument("--latency-jitter-us", type=int, default=None)
    p.add_argument("--drop-prob", type=float, default=None)
    p.add_argument("--participation", type=float, default=None)
    p.add_argument("--seed", type=int, default=None)
    p.add_argument("--no-flatten", action="store_true",
                   help="skip EOD flatten (engine default flattens)")
    p.add_argument("--json", action="store_true",
                   help="print the parsed summary as one JSON document")


def run(args) -> int:
    root = util.root()
    out = util.env_or(args.out, "ARTH_OUT",
                      str(root / "data/backtests" /
                          f"run_{time.strftime('%Y%m%d_%H%M%S')}"))
    data = util.env_or(args.data, "ARTH_DATA",
                       str(root / "data/raw/market.ndjson"))
    strategy = util.env_or(
        args.strategy, "ARTH_STRATEGY",
        str(root / "config/strategies/momentum_v3.json"))
    charges = util.env_or(
        args.charges, "ARTH_CHARGES",
        str(root / "config/charges/india/2026-04-01/equity_intraday.json"))
    risk = util.env_or(args.risk, "ARTH_RISK",
                       str(root / "config/risk/risk.json"))

    if not root.joinpath(data).exists():
        raise SystemExit(f"error: feed missing at {data} — run `arth data generate`")
    util.ensure(root.joinpath(strategy), f"strategy config missing at {strategy}")

    binary = root / "cpp/bin/backtest"
    util.ensure(binary, "engine not built — run `arth build`")

    cmd = [str(binary), "--data", str(data), "--strategy", str(strategy),
           "--charges", str(charges), "--risk", str(risk), "--out", str(out)]
    pairs = (("--capital", args.capital), ("--tax", args.tax),
             ("--buffer", args.buffer), ("--latency-base-us", args.latency_base_us),
             ("--latency-jitter-us", args.latency_jitter_us),
             ("--drop-prob", args.drop_prob), ("--participation", args.participation),
             ("--seed", args.seed))
    for flag, val in pairs:
        if val is not None:
            cmd += [flag, str(val)]
    if args.no_flatten:
        cmd += ["--no-flatten"]

    res = util.run(cmd, verbose=args.verbose, quiet=args.quiet,
                   check=False, capture=True)
    if not args.json:
        util.emit(res.stdout or "")

    out_abs = root / out
    sfile = out_abs / "session.summary.json"
    if sfile.exists():
        try:
            s = json.loads(sfile.read_text())
            if args.json:
                util.json_out(s)
        except (OSError, json.JSONDecodeError):
            pass
    elif args.json:
        raise SystemExit(f"error: summary not found at {sfile}")
    return res.returncode