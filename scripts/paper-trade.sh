#!/usr/bin/env bash
# Back-compat shim -> arth paper start (foreground, with dashboard)
set -euo pipefail
exec "$(cd "$(dirname "$0")/.." && pwd)/bin/arth" paper start "$@"