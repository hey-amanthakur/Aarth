#!/usr/bin/env bash
# Emergency kill switch: trip the on-disk kill switch (honoured by the C++
# engine before it places another order), then stop all Arth processes
# (paper engine, dashboard server, any sim).
set -uo pipefail

# 1. Trip the engine-level kill switch first. RiskEngine arms this path, so a
#    running engine refuses new orders the instant this file appears.
KILL_FILE="/tmp/arth/kill"
mkdir -p "$(dirname "$KILL_FILE")"
touch "$KILL_FILE" && echo "engine kill switch tripped ($KILL_FILE)"

# 2. Brokers/gateways any named Arth python engine.
pkill -f "api/run_paper.py" 2>/dev/null && echo "killed paper engine" || true
# 3. Dashboard WS/REST server.
pkill -f "dist/server.js" 2>/dev/null && echo "killed dashboard server" || true
# 4. Any in-flight backtest CLI (defensive).
pkill -f "cpp/bin/backtest" 2>/dev/null && echo "killed backtest" || true

echo "kill switch: all arth processes stopped."
