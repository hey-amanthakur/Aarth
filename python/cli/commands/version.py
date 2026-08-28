# arth version
from __future__ import annotations

from .. import util

NAME = "version"
HELP = "Print the ARTH version plus a platform summary"


def add_args(p) -> None:
    p.add_argument("--json", action="store_true", help="machine-readable")


def run(args) -> int:
    from .. import _app_version
    version = _app_version()
    info = {"version": version, "commit": "unknown", "branch": "unknown"}

    g = util.run(["git", "log", "-1", "--format=%h"], cwd=util.root(),
                 check=False, capture=True)
    if g.returncode == 0:
        info["commit"] = g.stdout.strip()
    b = util.run(["git", "rev-parse", "--abbrev-ref", "HEAD"], cwd=util.root(),
                 check=False, capture=True)
    if b.returncode == 0:
        info["branch"] = b.stdout.strip()

    if args.json:
        util.json_out(info)
    else:
        print(f"arth {info['version']}  (commit {info['commit']}, {info['branch']})")
    return util.EXIT_OK