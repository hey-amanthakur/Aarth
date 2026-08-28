# arth config list | show | validate
from __future__ import annotations

import json
import math
import re
from glob import glob

from .. import util

NAME = "config"
HELP = "Enumerate and validate charges / strategies / risk configs"

GROUPS = {
    "charges": "config/charges/**/*.json",
    "strategies": "config/strategies/*.json",
    "risk": "config/risk/*.json",
}


def _all_configs(group_key: str) -> list:
    root = util.root()
    from pathlib import Path as _P
    json_files = sorted(glob(str(root / GROUPS[group_key]), recursive=True))
    json_files = [f for f in json_files if "schema" not in Path(f).name]
    if json_files:
        return json_files
    # Some configs may exist only as YAML mirrors.
    ext = {"strategies": "*.yaml", "risk": "*.yaml"}.get(group_key)
    if ext:
        return sorted(glob(str(root / f"config/{group_key}/{ext}")))
    return []


def add_args(p) -> None:
    sub = p.add_subparsers(dest="action", metavar="list|show|validate",
                           required=True)

    sub.add_parser("list", help="enumerate available configs").set_defaults(func=_list)

    sh = sub.add_parser("show", help="pretty-print a config")
    sh.add_argument("path")
    sh.set_defaults(func=_show)

    v = sub.add_parser("validate", help="structural validation of a config")
    v.add_argument("path")
    v.set_defaults(func=_validate)


def _resolve(path: str):
    root = util.root()
    p = root / path if not path.startswith("/") else util.from_root(path)
    if not p.exists():
        raise SystemExit(f"error: no such config: {p}")
    return p


def _list(args) -> int:
    for group in ("charges", "strategies", "risk"):
        files = _all_configs(group)
        if files:
            print(f"{group}:")
            for f in files:
                print(f"  {f.replace(str(util.root()) + '/', '')}")
        else:
            print(f"{group}: (none)")
    return util.EXIT_OK


def _load(path, name: str) -> dict:
    """Parse JSON in-process; delegate YAML to the venv (has PyYAML)."""
    if path.suffix in (".yaml", ".yml"):
        code = ("import sys,yaml,json;"
                "print(json.dumps(yaml.safe_load(open(sys.argv[1]).read())))")
        res = util.run([util.python(), "-c", code, str(path)],
                       check=False, capture=True)
        if res.returncode != 0:
            raise SystemExit(f"error: cannot parse YAML {name} "
                             f"(need PyYAML in {util.python()}): {res.stderr.strip()}")
        return json.loads(res.stdout) or {}
    try:
        return json.loads(path.read_text())
    except json.JSONDecodeError as e:
        raise SystemExit(f"error: {name} is not valid JSON: {e}")


def _show(args) -> int:
    p = _resolve(args.path)
    if p.suffix in (".yaml", ".yml"):
        util.emit(p.read_text())
    else:
        try:
            util.json_out(json.loads(p.read_text()))
        except json.JSONDecodeError as e:
            raise SystemExit(f"error: invalid JSON: {e}")
    return util.EXIT_OK


def _nonneg_num(v, what):
    if not isinstance(v, (int, float)) or isinstance(v, bool):
        raise util.Error(f"{what}: expected a number")
    if not math.isfinite(v) or v < 0:
        raise util.Error(f"{what}: must be finite and >= 0")


def _require(d: dict, key: str, what: str):
    if key not in d:
        raise util.Error(f"{what}: missing required key '{key}'")


def _known_strategy_classes(root) -> set[str]:
    """Discover registered strategy classes from the C++ registry (kept in sync
    with the code, so adding a strategy needs no CLI change)."""
    classes = set()
    for src in glob(str(root / "cpp/src/strategy/**/*.cpp"), recursive=True) + \
            glob(str(root / "cpp/src/strategy/**/*.hpp"), recursive=True):
        for m in re.finditer(r'register_class\(\s*"([^"]+)"', open(src).read()):
            classes.add(m.group(1))
    return classes


def _validate_strategy(path, d: dict, root) -> int:
    try:
        _require(d, "strategy", "strategy")
        st = d["strategy"]
        if not isinstance(st, dict):
            raise util.Error("strategy: expected an object")
        klass = st.get("class")
        if not isinstance(klass, str) or not klass:
            raise util.Error("strategy.class: expected a non-empty string")
        known = _known_strategy_classes(root)
        if known and klass not in known:
            raise util.Error(
                f"strategy.class '{klass}' is not registered (known: "
                f"{sorted(known)})")
        symbols = st.get("symbols")
        if not isinstance(symbols, list) or not symbols:
            raise util.Error("strategy.symbols: must be a non-empty list")
        _require(st, "params", "strategy")
        for k in ("lookback", "entry_threshold"):
            if k in st["params"]:
                _nonneg_num(st["params"][k], f"strategy.params.{k}")
        print(f"config validate: strategy ok "
              f"(class={klass}, symbols={len(symbols)})")
        return util.EXIT_OK
    except util.Error as e:
        print(f"config validate: FAIL — {e}")
        return util.EXIT_ERR


def _validate_charges(path, d: dict) -> int:
    try:
        for key in ("instrument", "exchange", "effective_from"):
            _require(d, key, "charges")
        if not isinstance(d.get("brokerage"), dict) or "type" not in d["brokerage"]:
            raise util.Error("charges.brokerage: expected {type, ...}")
        for fee, numkeys in (("stt", ("buy", "sell")),
                             ("exchange_transaction", ("percentage",)),
                             ("sebi_fee", ("per_crore_paise",)),
                             ("stamp_duty", ("buy", "sell")),
                             ("gst", ("rate",))):
            _require(d, fee, "charges")
            obj = d[fee]
            if not isinstance(obj, dict) or not all(isinstance(v, (int, float))
                                                    and not isinstance(v, bool)
                                                    and math.isfinite(v) and v >= 0
                                                    for k, v in obj.items()
                                                    if k in numkeys):
                raise util.Error(f"charges.{fee}: bad numeric fields "
                                 f"(need {numkeys}, finite, >= 0)")
        print(f"config validate: charges ok "
              f"({d.get('instrument')} @ {d.get('exchange')}, "
              f"brokerage={d['brokerage'].get('type')})")
        return util.EXIT_OK
    except util.Error as e:
        print(f"config validate: FAIL — {e}")
        return util.EXIT_ERR


def _validate_risk(path, d: dict) -> int:
    try:
        _require(d, "risk_engine", "risk")
        re_ = d["risk_engine"]
        if not isinstance(re_, dict):
            raise util.Error("risk.risk_engine: expected an object")
        for key in ("hard_limits", "market_guard"):
            _require(re_, key, "risk.risk_engine")
        print("config validate: risk ok")
        return util.EXIT_OK
    except util.Error as e:
        print(f"config validate: FAIL — {e}")
        return util.EXIT_ERR


def _validate(args) -> int:
    p = _resolve(args.path)
    rel = str(p).replace(str(util.root()) + "/", "")
    d = _load(p, rel)
    if "strategy" in d:
        return _validate_strategy(p, d, util.root())
    if "risk_engine" in d:
        return _validate_risk(p, d)
    if "instrument" in d and "brokerage" in d:
        return _validate_charges(p, d)
    print(f"config validate: no schema detected in {rel} "
          "(expected strategy / charges / risk shape)")
    return util.EXIT_ERR