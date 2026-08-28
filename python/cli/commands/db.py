# arth db up | init | psql | status | down — Postgres accounting ledger.
from __future__ import annotations

import json
import subprocess
import sys
import time

from .. import util

NAME = "db"
HELP = "Postgres accounting ledger (docker compose)"


def _compose(root):
    return ["docker", "compose", "-f",
            str(root / "docker/docker-compose.yml")]


def add_args(p) -> None:
    sub = p.add_subparsers(dest="action", metavar="up|init|psql|status|down",
                           required=True)

    sub.add_parser("up", help="start Postgres and wait for healthy").set_defaults(func=_up)
    sub.add_parser("init", help="apply schema.sql + seed.sql").set_defaults(func=_init)
    sub.add_parser("down", help="stop Postgres").set_defaults(func=_down)

    ps = sub.add_parser("psql", help="open an interactive psql shell")
    ps.add_argument("args", nargs="*", help="extra psql args")
    ps.set_defaults(func=_psql)

    st = sub.add_parser("status", help="health + row counts")
    st.add_argument("--json", action="store_true")
    st.set_defaults(func=_status)


def _up(args) -> int:
    root = util.root()
    util.ensure(root / "docker/docker-compose.yml", "docker compose file missing")
    util.run(_compose(root) + ["up", "-d", "db"], verbose=args.verbose)
    for _ in range(30):
        r = util.run(_compose(root) + ["exec", "-T", "db", "pg_isready",
                                       "-U", "arth", "-d", "arth"],
                     check=False, quiet=True)
        if r.returncode == 0:
            print("db: healthy")
            return util.EXIT_OK
        time.sleep(1)
    print("db: container did not become healthy in time")
    return util.EXIT_ERR


def _psql(root, extra) -> int:
    cmd = _compose(root) + ["exec", "db", "psql", "-U", "arth", "-d", "arth"]
    if extra:
        cmd += ["-c", " ".join(extra)]
    return util.run(cmd, verbose=True).returncode


def _psql_cli(args) -> int:
    return _psql(util.root(), args.args)


def psql_script(root, sql_rel: str) -> int:
    """Non-interactive: apply a given repo SQL file via stdin."""
    sql = root / sql_rel
    util.ensure(sql, f"sql file missing: {sql_rel}")
    with open(sql, "rb") as f:
        p = util.bg(["docker", "compose", "-f",
                     str(root / "docker/docker-compose.yml"),
                     "exec", "-T", "db", "psql", "-U", "arth", "-d", "arth",
                     "-v", "ON_ERROR_STOP=1", "-f", "-"],
                    stdin=f, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    res = p.communicate()
    p.wait()
    if p.returncode != 0 and res[0]:
        sys.stderr.write(res[0].decode())
    return p.returncode


def _init(args) -> int:
    root = util.root()
    # schema first (fresh volume also auto-runs it via entrypoint initdb).
    if psql_script(root, "sql/schema.sql") != 0:
        print("db: schema apply failed")
        return util.EXIT_ERR
    if psql_script(root, "sql/seed.sql") != 0:
        print("db: seed apply failed")
        return util.EXIT_ERR
    print("db: schema + seed applied")
    return util.EXIT_OK


def _down(args) -> int:
    util.run(_compose(util.root()) + ["down"], verbose=args.verbose)
    print("db: stopped")
    return util.EXIT_OK


def _status(args) -> int:
    root = util.root()
    ps = util.run(_compose(root) + ["ps", "db", "--format", "json"],
                  check=False, quiet=True, capture=True)
    healthy = False
    if ps.returncode == 0:
        try:
            blob = json.loads(ps.stdout) if ps.stdout.strip().startswith("[") \
                else json.loads(ps.stdout)
            state = blob[0]["Health"] if isinstance(blob, list) else blob["Health"]
            healthy = state == "healthy"
        except (json.JSONDecodeError, KeyError, IndexError):
            healthy = "healthy" in ps.stdout

    rows = {}
    if healthy:
        q = "SELECT 'ledger', count(*) FROM ledger UNION ALL " \
            "SELECT 'orders', count(*) FROM orders;"
        r = util.run(_compose(root) + ["exec", "-T", "db", "psql", "-U", "arth",
                                       "-d", "arth", "-t", "-A", "-c", q],
                     check=False, quiet=True, capture=True)
        if r.returncode == 0:
            for line in r.stdout.splitlines():
                parts = line.split("|")
                if len(parts) == 2:
                    rows[parts[0]] = int(parts[1])

    if args.json:
        util.json_out({"healthy": healthy, "rows": rows})
    else:
        print(f"db: {'healthy' if healthy else 'not healthy'} "
              f"({' '.join(f'{k}={v}' for k, v in rows.items()) if rows else 'n/a'})")
    return util.EXIT_OK