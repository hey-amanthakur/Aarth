# arth demo — end-to-end walkthrough (build → data → research → backtest).
from __future__ import annotations

from .. import util

NAME = "demo"
HELP = "End-to-end walkthrough: build, data, research, backtest"


def add_args(p) -> None:
    p.add_argument("--json", action="store_true")


def run(args) -> int:
    script = util.from_root("run_demo.sh")
    util.ensure(script, "demo script missing")
    res = util.run(["bash", str(script)], verbose=args.verbose, quiet=args.quiet,
                   check=False)
    print("demo:", "ok" if res.returncode == 0 else f"failed (exit={res.returncode})")
    return res.returncode