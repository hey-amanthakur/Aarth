# arth test
from __future__ import annotations

from .. import util

NAME = "test"
HELP = "Run tests (all | cpp | python | typescript)"


def add_args(p) -> None:
    p.add_argument("tier", nargs="?", default="all",
                   choices=("all", "cpp", "python", "typescript"),
                   help="which tier to test (default: all)")
    p.add_argument("-k", "--grep", default=None, metavar="PATTERN",
                   help="cpp: run only tests whose name contains PATTERN")
    p.add_argument("-c", "--category", choices=("all", "unit", "property"),
                   default="all", help="cpp: unit vs property vs all (default all)")


def _run_cpp(args) -> int:
    cpp = util.from_root("cpp")
    runner = cpp / "bin" / "run_tests"
    util.ensure(runner, "test runner not built — run `arth build`")
    cmd = [str(runner)]
    if args.grep:
        cmd += ["-t", args.grep]
    res = util.run(cmd, cwd=cpp, verbose=args.verbose, quiet=args.quiet)
    if not util.quiet_on():
        print("cpp: ok")
    return res.returncode


def _run_python(args) -> int:
    util.ensure(util.from_root("python", "tests"),
                "python tests directory missing")
    py = util.python()
    cmd = [py, "-m", "pytest", "-q", "tests"]
    res = util.run(cmd, cwd=util.from_root("python"),
                   verbose=args.verbose, quiet=args.quiet)
    if not util.quiet_on():
        print("python: ok")
    return res.returncode


def _run_ts(args) -> int:
    ts = util.from_root("typescript")
    util.ensure(ts / "package.json", "typescript app missing")
    if not (ts / "node_modules").exists():
        raise SystemExit("typescript: node_modules missing — run `npm install`")
    res = util.run(["npm", "run", "typecheck"], cwd=ts,
                   verbose=args.verbose, quiet=args.quiet)
    if not util.quiet_on():
        print("typescript: ok")
    return res.returncode


def run(args) -> int:
    tiers = {"all": ("cpp", "python", "typescript")}[args.tier] \
        if args.tier == "all" else (args.tier,)
    failed = 0
    for tier in tiers:
        r = {"cpp": _run_cpp, "python": _run_python,
             "typescript": _run_ts}[tier](args)
        if r != 0:
            failed += r
            if not util.quiet_on():
                print(f"{tier}: FAILED ({r})")
    return failed if failed else util.EXIT_OK