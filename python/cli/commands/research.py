# arth research — Python cost-aware edge study (R&D tier).
from __future__ import annotations

import json
import re

from .. import util

NAME = "research"
HELP = "Cost-aware edge study: does the signal clear transaction costs?"


def add_args(p) -> None:
    charges = str(util.from_root(
        "config/charges/india/2026-04-01/equity_intraday.json"))
    p.add_argument("--data", default=None,
                   help="NDJSON feed (default: $ARTH_DATA or data/raw/market.ndjson)")
    p.add_argument("--charges", default=None,
                   help=f"charges config (default: {charges})")
    p.add_argument("--lookback", type=int, default=None,
                   help="signal lookback window (default: 40)")
    p.add_argument("--entry-th", type=float, default=None,
                   help="entry threshold (default: 0.6)")
    p.add_argument("--qty", type=int, default=None,
                   help="quantity per side (default: 100)")
    p.add_argument("--symbols", nargs="*", default=None,
                   help="restrict to these symbols (default: all in feed)")
    p.add_argument("--json", action="store_true")


def run(args) -> int:
    venv = util.from_root("python", ".venv", "bin", "python")
    script = util.from_root("python", "research", "run_research.py")
    util.ensure(script, "research driver missing")
    interp = str(venv) if venv.exists() else util.python()

    data = util.env_or(args.data, "ARTH_DATA",
                       str(util.from_root("data/raw/market.ndjson")))
    charges = util.env_or(
        args.charges, "ARTH_CHARGES",
        str(util.from_root("config/charges/india/2026-04-01/equity_intraday.json")))
    if not util.from_root(data).exists():
        raise SystemExit(f"error: feed missing at {data} — run `arth data generate`")

    cmd = [interp, str(script), "--data", data, "--charges", charges]
    if args.lookback is not None:
        cmd += ["--lookback", str(args.lookback)]
    if args.entry_th is not None:
        cmd += ["--entry-th", str(args.entry_th)]
    if args.qty is not None:
        cmd += ["--qty", str(args.qty)]
    if args.symbols:
        cmd += ["--symbols"] + args.symbols

    res = util.run(cmd, verbose=args.verbose, quiet=args.quiet,
                   check=False, capture=True)
    out = res.stdout or ""
    if not args.json:
        util.emit(out)
    verdict = "REJECT"
    m = re.search(r"\b(APPROVE|REJECT)\b", out)
    if m:
        verdict = m.group(1)
    if args.json:
        util.json_out({
            "verdict": verdict,
            "command": cmd,
            "exit": res.returncode,
        })
    return util.EXIT_OK if verdict == "APPROVE" else util.EXIT_REJECT