#!/usr/bin/env bash
# Backup config, SQL schema, scripts, and docs to a timestamped tarball.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="${1:-$ROOT/backups}"
STAMP="$(date +%Y%m%d_%H%M%S)"
mkdir -p "$DEST"

tar -czf "$DEST/arth_backup_$STAMP.tgz" \
  --exclude '*.pyc' --exclude '__pycache__' --exclude '.venv' --exclude 'node_modules' \
  -C "$ROOT" \
  config sql scripts docs python/research python/api python/tests \
  typescript/src typescript/public typescript/tsconfig.json typescript/package.json

echo "backup -> $DEST/arth_backup_$STAMP.tgz"
