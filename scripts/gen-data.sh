#!/usr/bin/env bash
# Back-compat shim -> arth data generate [OUT]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [[ $# -ge 1 ]]; then
    exec "$ROOT/bin/arth" data generate --out "$1"
fi
exec "$ROOT/bin/arth" data generate