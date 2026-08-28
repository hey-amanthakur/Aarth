#!/usr/bin/env bash
# Emergency kill switch: stop all Arth processes (paper engine, dashboard server, any sim).
set -uo pipefail

# 1. Brokers/gateways any named Arth python engine.
pkill -f "api/run_paper.py" 2>/dev/null && echo "killed paper engine" || true
# 2. Dashboard WS/REST server.
pkill -f "dist/server.js" 2>/dev/null && echo "killed dashboard server" || true
# 3. Any in-flight backtest CLI (defensive).
pkill -f "cpp/bin/backtest" 2>/dev/null && echo "killed backtest" || true

echo "kill switch: all arth processes stopped."
