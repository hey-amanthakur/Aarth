#!/usr/bin/env bash
# Back-compat shim -> arth build
set -euo pipefail
exec "$(cd "$(dirname "$0")/.." && pwd)/bin/arth" build "$@"