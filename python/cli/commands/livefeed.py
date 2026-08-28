# arth livefeed start | stop | status — unofficial NSE/BSE quote tap.
from __future__ import annotations

import time
from pathlib import Path

from .. import util

NAME = "livefeed"
HELP = "Unofficial NSE/BSE live-quote tap -> NDJSON for the paper tier"

PID = Path("data/live/livefeed.pid")
LOG = Path("data/live/livefeed.log")


def add_args(p) -> None:
    sub = p.add_subparsers(dest="action", metavar="start|stop|status",
                           required=True)

    s = sub.add_parser("start", help="start streaming quotes to NDJSON")
    s.add_argument("--exchanges", default=None,
                   help="comma list NSE,BSE (default: $ARTH_EXCHANGES or BSE)")
    s.add_argument("--symbols", default=None,
                   help="comma list (default: momentum_v3 strategy set)")
    s.add_argument("--out", default=None,
                   help="dest file (default: data/live/feed.ndjson)")
    s.add_argument("--interval", type=float, default=None,
                   help="poll seconds (default: config/feeds/live.json)")
    s.add_argument("--check", action="store_true",
                   help="one poll per exchange, print, exit — no daemon")
    s.add_argument("--daemon", action="store_true",
                   help="background (pid in data/live/livefeed.pid)")
    s.set_defaults(func=_start)

    st = sub.add_parser("stop", help="stop a running livefeed")
    st.set_defaults(func=_stop)

    st2 = sub.add_parser("status", help="livefeed state")
    st2.add_argument("--json", action="store_true")
    st2.set_defaults(func=_status)


def _start(args) -> int:
    root = util.root()
    script = root / "python/datafeed/livefeed.py"
    util.ensure(script, "livefeed module missing")
    cmd = [util.python(), str(script)]
    if args.exchanges:
        cmd += ["--exchanges", args.exchanges]
    if args.symbols:
        cmd += ["--symbols", args.symbols]
    if args.out:
        cmd += ["--out", args.out]
    if args.interval is not None:
        cmd += ["--interval", str(args.interval)]
    if args.check:
        cmd += ["--check"]

    if args.check:
        return util.run(cmd, verbose=args.verbose, quiet=args.quiet,
                        check=False).returncode

    if args.daemon:
        pidfile = root / PID
        pidfile.parent.mkdir(parents=True, exist_ok=True)
        logfh = open(root / LOG, "a")
        proc = util.bg(cmd, stdout=logfh, stderr=util.STDOUT)
        util.write_pid(pidfile, proc.pid)
        print(f"livefeed pid={proc.pid} (log: {root / LOG})")
        return util.EXIT_OK
    return util.run(cmd, verbose=args.verbose, quiet=args.quiet,
                    check=False).returncode


def _stop(args) -> int:
    root = util.root()
    pid = util.read_pid(root / PID)
    if pid and util.kill_pid(pid):
        util.wait_gone(pid)
        try:
            (root / PID).unlink()
        except FileNotFoundError:
            pass
        print(f"livefeed stopped (was pid={pid})")
    else:
        print("livefeed: not running")
    return util.EXIT_OK


def _status(args) -> int:
    root = util.root()
    pid = util.read_pid(root / PID)
    out = root / "data/live/feed.ndjson"
    lines = 0
    if out.exists():
        lines = sum(1 for _ in open(out)) if out.stat().st_size else 0
    info = {
        "pid": pid,
        "running": bool(pid and util.pid_alive(pid)),
        "out": str(out),
        "lines": lines,
    }
    if args.json:
        util.json_out(info)
    else:
        state = "running" if info["running"] else "stopped"
        print(f"livefeed: {state}" + (f" (pid={pid})" if info["running"] else ""))
        print(f"  out={out} lines={lines}")
    return util.EXIT_OK