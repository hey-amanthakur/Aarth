# arth paper start | stop | status — Python paper-trading engine.
from __future__ import annotations

import os
import time
from pathlib import Path

from .. import util

NAME = "paper"
HELP = "Python paper-trading engine for the live snapshot"

PID = Path("data/live/paper.pid")
LOG = Path("data/live/paper.log")
SNAP = Path("data/live/snapshot.json")


def add_args(p) -> None:
    sub = p.add_subparsers(dest="action", metavar="start|stop|status",
                           required=True)

    s = sub.add_parser("start", help="run the paper engine")
    s.add_argument("--data", default=None)
    s.add_argument("--charges", default=None)
    s.add_argument("--capital", type=float, default=None)
    s.add_argument("--sleep-ms", type=float, default=None)
    s.add_argument("--no-dash", action="store_true",
                   help="engine only; do not start the dashboard")
    s.add_argument("--daemon", action="store_true",
                   help="background the engine (pid in data/live/paper.pid)")
    s.set_defaults(func=_start)

    st = sub.add_parser("stop", help="stop a running paper engine")
    st.set_defaults(func=_stop)

    st2 = sub.add_parser("status", help="engine + snapshot state")
    st2.add_argument("--json", action="store_true")
    st2.set_defaults(func=_status)


def _runner(root):
    venv = root / "python/.venv/bin/python"
    assert venv.exists(), f"venv missing at {venv} — create it or run python tier"
    return venv


def _start(args) -> int:
    root = util.root()
    out = root / SNAP
    data = util.env_or(args.data, "ARTH_DATA",
                       str(root / "data/raw/market.ndjson"))
    charges = util.env_or(
        args.charges, "ARTH_CHARGES",
        str(root / "config/charges/india/2026-04-01/equity_intraday.json"))
    capital = util.env_or(args.capital, "ARTH_CAPITAL", 1_000_000)
    sleep_ms = util.env_or(args.sleep_ms, "ARTH_SLEEP_MS", 0)

    if not (root / data).exists():
        raise SystemExit(f"error: feed missing at {data} — run `arth data generate`")

    script = root / "python/api/run_paper.py"
    util.ensure(script, "paper engine missing")
    cmd = [_runner(root), str(script), "--data", str(data),
           "--charges", str(charges), "--capital", str(capital),
           "--out", str(out), "--sleep-ms", str(sleep_ms)]

    if args.daemon:
        out.parent.mkdir(parents=True, exist_ok=True)
        log = root / LOG
        logfh = open(log, "a")
        proc = util.bg(cmd, stdout=logfh, stderr=util.STDOUT)
        util.write_pid(root / PID, proc.pid)
        print(f"paper engine pid={proc.pid} -> {out} (log: {log})")
    else:
        util.run(cmd, verbose=args.verbose, quiet=args.quiet)

    if args.no_dash:
        return util.EXIT_OK
    from .dash import start as _dash_start
    try:
        _dash_start(args, root, snapshot=str(out))
    except SystemExit as e:
        if e.code and int(e.code) not in (0, util.EXIT_OK):
            print(f"paper: dashboard failed to start (engine ok): {e}")
    return util.EXIT_OK


def _stop(args) -> int:
    root = util.root()
    pid = util.read_pid(root / PID)
    from . import dash as dash_mod
    dash_mod.stop(root)
    if pid and util.kill_pid(pid):
        util.wait_gone(pid)
        try:
            (root / PID).unlink()
        except FileNotFoundError:
            pass
        print(f"paper engine stopped (was pid={pid})")
    else:
        print("paper engine: not running")
    return util.EXIT_OK


def _status(args) -> int:
    root = util.root()
    pid = util.read_pid(root / PID)
    snap = root / SNAP
    fresh = snap.exists() and time.time() - snap.stat().st_mtime < 60
    info = {
        "pid": pid,
        "running": bool(pid and util.pid_alive(pid)),
        "snapshot": str(snap),
        "snapshot_exists": snap.exists(),
        "snapshot_fresh": fresh,
    }
    if args.json:
        util.json_out(info)
    else:
        state = "running" if info["running"] else "stopped"
        snap_state = ("fresh" if fresh else "stale") if snap.exists() else "absent"
        print(f"paper engine: {state}" + (f" (pid={pid})" if info["running"] else ""))
        print(f"snapshot: {snap} [{snap_state}]")
    return util.EXIT_OK