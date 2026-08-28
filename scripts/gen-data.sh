#!/usr/bin/env bash
# Generate synthetic market data feed for the demo/simulator.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$ROOT/data/raw/market.ndjson}"
DAYS="${ARTH_DAYS:-1}"
TICKS="${ARTH_TICKS:-300}"
SEED="${ARTH_SEED:-42}"

mkdir -p "$(dirname "$OUT")"
"$ROOT/cpp/bin/gen-market-data" --out "$OUT" --days "$DAYS" --ticks "$TICKS" --seed "$SEED"
echo "generated -> $OUT"
