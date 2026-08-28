#!/usr/bin/env bash
# Build the C++ engine (uses Makefile since cmake is unavailable on this box).
set -euo pipefail
cd "$(dirname "$0")/../cpp"
make -j"${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}" "$@"
echo "build ok -> $(pwd)/bin"
