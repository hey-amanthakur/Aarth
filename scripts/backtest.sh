#!/usr/bin/env bash
# Back-compat shim -> arth backtest (auto-generates feed if missing)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${ARTH_DATA:-$ROOT/data/raw/market.ndjson}"
[[ -f "$DATA" ]] || "$ROOT/bin/arth" data generate --out "$DATA"
exec "$ROOT/bin/arth" backtest "$@"