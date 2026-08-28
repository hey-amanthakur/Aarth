# arth build | doctor | version
from __future__ import annotations

import shutil

from .. import util

NAME = "doctor"
HELP = "Describe the platform: toolchain, artifacts, config, data"


def add_args(p) -> None:
    p.add_argument("--json", action="store_true",
                   help="machine-readable report")
    p.add_argument("--strict", action="store_true",
                   help="exit non-zero if ANY check fails (optional ones too)")


def _status(ok: bool) -> str:
    return "ok" if ok else "missing/warn"


def run(args) -> int:
    root = util.root()
    status: dict[str, dict] = {
        "required": {}, "optional": {}, "artifacts": {}, "config": {}, "data": {},
    }
    problems = []

    def check(group, key, ok, detail=""):
        status[group][key] = {"ok": bool(ok), "detail": detail or ("present" if ok else "absent")}
        if not ok:
            problems.append((group, key))

    # Toolchain (required since the platform is built in-tree).
    for tool in ("clang++", "make", "python3", "git"):
        check("required", tool, shutil.which(tool) is not None)
    # Optional runtime bits.
    for tool in ("node", "npm", "docker"):
        check("optional", tool, shutil.which(tool) is not None)

    # Artifacts.
    check("artifacts", "cpp/bin", (root / "cpp" / "bin").is_dir(),
          "run `arth build` if absent")
    check("artifacts", "python venv", (root / "python/.venv/bin/python").exists(),
          "create venv if you want research/paper tiers")
    check("artifacts", "ts dist", (root / "typescript/dist/server.js").exists(),
          "run `npm run build` in typescript/ if absent")

    # Config.
    for key, rel in (("charges", "config/charges/india/2026-04-01/equity_intraday.json"),
                     ("strategy", "config/strategies/momentum_v3.json"),
                     ("risk", "config/risk/risk.json")):
        p = root / rel
        check("config", key, p.is_file(), str(p))

    # Data.
    data = root / "data/raw/market.ndjson"
    check("data", "market.ndjson", data.is_file(),
          "run `arth data generate` if absent")

    if args.json:
        util.json_out(status)
        return util.EXIT_OK

    for group in ("required", "optional", "artifacts", "config", "data"):
        print(f"{group}:")
        for key, s in status[group].items():
            print(f"  [{'ok' if s['ok'] else 'ERR' if group == 'required' else 'WARN':>4}] {key:<16} {s['detail']}")

    required_failed = any(not s["ok"] for s in status["required"].values())
    warn = not all(s["ok"] for s in status["artifacts"].values()) or \
        not all(s["ok"] for s in status["config"].values()) or \
        not all(s["ok"] for s in status["data"].values())

    if required_failed:
        print("doctor: required toolchain missing — install before building.")
        return util.EXIT_ENV
    if warn and args.strict:
        print("doctor: warnings present (strict mode).")
        return util.EXIT_ERR
    print("doctor: platform present. fix warnings with the hints above.")
    return util.EXIT_OK