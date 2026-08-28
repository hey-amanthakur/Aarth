# arth build
from __future__ import annotations

from .. import util

NAME = "build"
HELP = "Compile the C++ engine, tools, and tests"


def add_args(p) -> None:
    p.add_argument("-c", "--clean", action="store_true",
                   help="make clean first")
    p.add_argument("-j", "--jobs", type=int, default=None,
                   help=f"parallel jobs (default: {util.nproc()})")
    p.add_argument("--no-tests", action="store_true",
                   help="build engine + tools only, skip test targets")


def run(args) -> int:
    cpp = util.from_root("cpp")
    util.ensure(cpp / "Makefile", "C++ engine source not found (repo root?)")

    if args.clean:
        util.run(["make", "clean"], cwd=cpp, verbose=args.verbose,
                 quiet=args.quiet)
    targets = ["bin/backtest", "bin/gen-market-data"] \
        if args.no_tests else []
    util.run(["make", "-j", str(args.jobs or util.nproc())] + targets,
             cwd=cpp, verbose=args.verbose, quiet=args.quiet)
    if not util.quiet_on():
        print("build ok -> cpp/bin")
    return util.EXIT_OK