# arth dash start | stop | status — TypeScript dashboard server (WS/REST).
from __future__ import annotations

import os
import subprocess
import time
from pathlib import Path

from .. import util

NAME = "dash"
HELP = "Dashboard server: WS :8787, REST :8788"

PID = Path("typescript/.dash.pid")
SNAP = Path("data/live/snapshot.json")


def add_args(p) -> None:
    sub = p.add_subparsers(dest="action", metavar="start|stop|status",
                           required=True)

    s = sub.add_parser("start", help="start the dashboard server")
    s.add_argument("--port", type=int, default=None,
                   help=f"base port (default: {util.env_or(None, 'ARTH_PORT', 8787)})")
    s.add_argument("--snapshot", default=None, help="path to the live snapshot")
    s.add_argument("--foreground", action="store_true",
                   help="run in the foreground (default: background daemon)")
    s.set_defaults(func=_start)

    st = sub.add_parser("stop", help="stop the dashboard server")
    st.set_defaults(func=_stop)

    st2 = sub.add_parser("status", help="dashboard liveness")
    st2.add_argument("--json", action="store_true")
    st2.set_defaults(func=_status)


def start(args, root, snapshot: str | None = None, port: int | None = None) -> int:
    """Programmatic entry (used by `arth paper start`)."""
    ts = root / "typescript"
    server = ts / "dist" / "server.js"
    if not server.exists():
        util.ensure(ts / "node_modules", f"typescript deps missing — run npm install in {ts}")
        util.run(["npm", "run", "build"], cwd=ts, verbose=args.verbose,
                 quiet=args.quiet)
        util.ensure(server, "dashboard build failed")

    snapshot = util.env_or(
        snapshot or getattr(args, "snapshot", None), "ARTH_SNAPSHOT",
        str(root / SNAP))
    port = util.env_or(port or getattr(args, "port", None), "ARTH_PORT", 8787)

    env = dict(os.environ, ARTH_SNAPSHOT=snapshot, ARTH_PORT=str(port))
    cmd = ["node", "dist/server.js"]
    pidfile = root / PID
    ts.mkdir(exist_ok=True)
    logfh = open(ts / "server.log", "a")
    proc = util.bg(cmd, cwd=ts, env=env, stdout=logfh, stderr=util.STDOUT)
    util.write_pid(pidfile, proc.pid)
    time.sleep(0.7)
    if getattr(args, "foreground", False):
        proc.communicate()
        return util.EXIT_OK
    print(f"dashboard pid={proc.pid} WS :{port} REST :{port + 1} (snapshot: {snapshot})")
    return util.EXIT_OK


def stop(root) -> int:
    pid = util.read_pid(root / PID)
    if pid and util.kill_pid(pid):
        util.wait_gone(pid)
        try:
            (root / PID).unlink()
        except FileNotFoundError:
            pass
        print("dashboard stopped")
    else:
        print("dashboard: not running")
    return util.EXIT_OK


def _start(args) -> int:
    return start(args, util.root())


def _stop(args) -> int:
    return stop(util.root())


def _status(args) -> int:
    root = util.root()
    pid = util.read_pid(root / PID)
    running = bool(pid and util.pid_alive(pid))
    info = {"pid": pid, "running": running}
    if args.json:
        util.json_out(info)
    else:
        print("dashboard: " + ("running" + (f" (pid={pid})" if pid else "") if running
                               else "stopped"))
    return util.EXIT_OK