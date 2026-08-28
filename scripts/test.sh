#!/usr/bin/env bash
# Back-compat shim -> arth test
set -euo pipefail
exec "$(cd "$(dirname "$0")/.." && pwd)/bin/arth" test "$@"