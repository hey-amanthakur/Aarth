# arth backup [--out DIR] [--list]
from __future__ import annotations

import time

from .. import util

NAME = "backup"
HELP = "Timestamped tarball of config, sql, scripts, docs, and sources"


def add_args(p) -> None:
    p.add_argument("--out", default=None,
                   help=f"dest dir (default: {util.from_root('backups')})")
    p.add_argument("--list", action="store_true",
                   help="list existing backups instead of creating one")


def run(args) -> int:
    root = util.root()
    dest = args.out or str(root / "backups")
    import os
    os.makedirs(dest, exist_ok=True)

    if args.list:
        import glob
        for f in sorted(glob.glob(f"{dest}/arth_backup_*.tgz")):
            print(f)
        return util.EXIT_OK

    stamp = time.strftime("%Y%m%d_%H%M%S")
    archive = f"{dest}/arth_backup_{stamp}.tgz"
    items = "config sql scripts docs python/research python/api python/tests " \
            "typescript/src typescript/public typescript/tsconfig.json " \
            "typescript/package.json"

    cmd = ["tar", "-czf", archive,
           "--exclude", "*.pyc", "--exclude", "__pycache__",
           "--exclude", ".venv", "--exclude", "node_modules",
           "-C", str(root)] + items.split()
    util.run(cmd, verbose=args.verbose, quiet=args.quiet)
    print(f"backup -> {archive}")
    return util.EXIT_OK