# arth kill — emergency stop.
from __future__ import annotations

import os
import re

from .. import util

NAME = "kill"
HELP = "Emergency stop: trip the kill switch, then stop all arth processes"


def add_args(p) -> None:
    p.add_argument("--yes", "-y", action="store_true",
                   help="skip the confirmation (never skipped by default)")


def run(args) -> int:
    root = util.root()
    print("arth kill: this stops ALL running arth processes. "
          "Re-running is always safe.")
    if not args.yes:
        # polite confirmation on a TTY; non-interactive input is fine too
        try:
            resp = input("Continue? [y/N] ")
        except EOFError:
            resp = "n"
        if resp.strip().lower() not in ("y", "yes"):
            print("aborted.")
            return util.EXIT_ERR

    # 1. Trip the engine-level kill switch FIRST (arms RiskEngine refusal path).
    kill_file = __import__("pathlib").Path("/tmp/arth/kill")
    kill_file.parent.mkdir(parents=True, exist_ok=True)
    kill_file.touch()
    print(f"engine kill switch tripped ({kill_file})")

    # 2. Stop named arth processes; each is best-effort.
    patterns = ("api/run_paper.py", "dist/server.js", "cpp/bin/backtest")
    for pat in patterns:
        res = util.run(["pkill", "-f", pat], check=False, quiet=True)
        if res.returncode in (0, 1):
            print(f"stopped: {pat}")

    # 3. Clear tracked pidfiles so `status` reports stopped.
    for pid in (root / "data/live/paper.pid", root / "typescript/.dash.pid"):
        try:
            pid.unlink()
        except FileNotFoundError:
            pass

    print("kill switch: all arth processes stopped.")
    return util.EXIT_OK