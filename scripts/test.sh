#!/usr/bin/env bash
# Run the full C++ unit + property test suite.
set -euo pipefail
cd "$(dirname "$0")/../cpp"
./bin/run_tests "$@"
