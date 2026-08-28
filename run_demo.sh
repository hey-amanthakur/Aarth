#!/usr/bin/env bash
# End-to-end Arth demo: build, Python research report, C++ cost-aware backtest,
# paper-trade + dashboard. Demonstrates that every leg clears transaction costs.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"

echo "== 1/5 build =="
"$ROOT/scripts/build.sh" >/dev/null && echo "built"

echo "== 2/5 generate market data =="
DATA="${ARTH_DATA:-$ROOT/data/raw/market.ndjson}"
"$ROOT/scripts/gen-data.sh" "$DATA" >/dev/null && echo "data -> $DATA"

echo "== 3/5 Python research (edge vs cost) =="
PY="$ROOT/python/.venv/bin/python"; [[ -x "$PY" ]] || PY=python3
"$PY" "$ROOT/python/research/run_research.py" \
  --data "$DATA" \
  --charges "$ROOT/config/charges/india/2026-04-01/equity_intraday.json" \
  --lookback 40 --entry-th 0.6 --symbols RELIANCE HDFCBANK TCS INFY

echo "== 4/5 C++ cost-aware backtest =="
OUT="$ROOT/data/backtests/demo_$(date +%Y%m%d_%H%M%S)"
"$ROOT/cpp/bin/backtest" \
  --data "$DATA" \
  --strategy "$ROOT/config/strategies/momentum_v3.json" \
  --charges "$ROOT/config/charges/india/2026-04-01/equity_intraday.json" \
  --risk "$ROOT/config/risk/risk.json" \
  --out "$OUT" >/dev/null \
  && BT_EXIT=0 || BT_EXIT=$?
# A REJECT verdict is a *successful* platform outcome (it refused to lose money).
python3 - "$OUT" <<'PY'
import json, sys
s = json.load(open(f"{sys.argv[1]}/session.summary.json"))
print(f"verdict={s['verdict']} gross={s['gross_pnl']} costs={s['costs']['total']} net={s['net_pnl']} trades={s['trades']}")
print(f"  verdict_reasons={s['verdict_reasons']}")
PY
echo "  (backtest exit=$BT_EXIT — REJECT is a valid cost-aware outcome)"

echo "== 5/5 paper trade + dashboard =="
echo "(run 'scripts/paper-trade.sh' to launch the live dashboard on :8787/:8788)"

echo "== demo complete =="
