#!/usr/bin/env bash
# Run the Python paper-trading engine (writes data/live/snapshot.json) and
# launch the TypeScript dashboard server on top of it.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PY="$ROOT/python/.venv/bin/python"
[[ -x "$PY" ]] || PY=python3

set -e
echo "== paper engine =="
"$PY" "$ROOT/python/api/run_paper.py" \
  --data "${ARTH_DATA:-$ROOT/data/raw/market.ndjson}" \
  --charges "${ARTH_CHARGES:-$ROOT/config/charges/india/2026-04-01/equity_intraday.json}" \
  --capital "${ARTH_CAPITAL:-1000000}" \
  --out "$ROOT/data/live/snapshot.json" \
  --sleep-ms "${ARTH_SLEEP_MS:-0}"

echo "== dashboard =="
cd "$ROOT/typescript"
ARTH_SNAPSHOT="$ROOT/data/live/snapshot.json" exec npm start
