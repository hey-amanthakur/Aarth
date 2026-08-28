#!/usr/bin/env bash
# Back-compat shim -> arth kill (non-interactive)
set -uo pipefail
exec "$(cd "$(dirname "$0")/.." && pwd)/bin/arth" kill --yes "$@"