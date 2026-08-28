# ARTH command-line facade: single entry point for every platform use case.
from __future__ import annotations

import os
import sys

from . import util


def _app_version() -> str:
    import re
    changelog = util.from_root("CHANGELOG.md")
    try:
        for line in changelog.read_text().splitlines():
            m = re.match(r"## \[(\d+\.\d+\.\d+)\]", line)
            if m:
                return m.group(1)
    except OSError:
        pass
    return "0.0.0"


def build_parser() -> "argparse.ArgumentParser":
    import argparse

    from . import commands

    parser = argparse.ArgumentParser(
        prog="arth",
        description="ARTH platform CLI: build, test, research, backtest, "
                    "paper-trade, dashboard, database, config.",
        allow_abbrev=False,
    )
    parser.add_argument("-V", "--version", action="version",
                        version=f"arth {_app_version()}")
    parser.add_argument("-v", "--verbose", action="store_true",
                        help="print the underlying commands as they run")
    parser.add_argument("-q", "--quiet", action="store_true",
                        help="suppress non-essential output")
    parser.add_argument("--root", default="",
                        help="repo root (default: auto-detected)")
    sub = parser.add_subparsers(dest="command", metavar="<command>")
    for mod in commands.all():
        subp = sub.add_parser(mod.NAME, help=mod.HELP, description=mod.HELP,
                              allow_abbrev=False)
        mod.add_args(subp)
        subp.set_defaults(_module=mod)
    return parser


def main(argv: list[str] | None = None) -> int:
    import argparse

    parser = build_parser()
    args = parser.parse_args(argv)

    if not getattr(args, "_module", None):
        parser.print_help()
        return util.EXIT_OK

    root = args.root or os.environ.get("ARTH_ROOT")
    util.set_root(root or str(util.from_root(".").resolve()))
    util.set_verbosity(args.verbose, args.quiet)

    try:
        func = getattr(args, "func", None)
        if func is not None:
            return func(args)
        return args._module.run(args)
    except SystemExit as e:
        return int(e.code or 0)
    except KeyboardInterrupt:
        return 130
    except Exception as e:  # pragmatic: one tidy error line beats a traceback
        sys.stderr.write(f"arth {args.command}: error: {e}\n")
        if args.verbose:
            raise
        return util.EXIT_ERR


if __name__ == "__main__":
    raise SystemExit(main())