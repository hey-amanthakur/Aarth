#!/usr/bin/env bash
# Run the C++ cost-aware backtest CLI from repo-relative defaults.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

DATA="${ARTH_DATA:-$ROOT/data/raw/market.ndjson}"
STRATEGY="${ARTH_STRATEGY:-$ROOT/config/strategies/momentum_v3.json}"
CHARGES="${ARTH_CHARGES:-$ROOT/config/charges/india/2026-04-01/equity_intraday.json}"
RISK="${ARTH_RISK:-$ROOT/config/risk/risk.json}"
OUT="${ARTH_OUT:-$ROOT/data/backtests/run_$(date +%Y%m%d_%H%M%S)}"

[[ -f "$DATA" ]] || "${ROOT}/scripts/gen-data.sh" "$DATA"

exec "$ROOT/cpp/bin/backtest" \
  --data "$DATA" \
  --strategy "$STRATEGY" \
  --charges "$CHARGES" \
  --risk "$RISK" \
  --out "$OUT" "$@"
