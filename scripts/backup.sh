#!/usr/bin/env bash
# Back-compat shim -> arth backup [OUT]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [[ $# -ge 1 ]]; then
    exec "$ROOT/bin/arth" backup --out "$1"
fi
exec "$ROOT/bin/arth" backup