# ARTH Command-Line Interface (CLI)

A single, discoverable entry point for every ARTH use case, designed to replace
ad-hoc `scripts/*.sh` + two binaries + a Python driver + `npm start` with one
tool. Goal: **one command to learn, zero new dependencies, CI-friendly.**

```
arth <command> [subcommand] [options]
```

---

## Design goals

1. **One tool for every tier.** Build, test, generate data, research,
   backtest, paper-trade, dashboard, kill switch, database, backup, config —
   all under `arth`.
2. **Zero dependencies.** Implemented in Python 3 **stdlib only** (`argparse`,
   `subprocess`, `json`). Works with or without a venv — no numpy/pandas needed
   to *drive* the platform.
3. **Familiar semantics.** `arth backtest` maps 1:1 onto
   `cpp/bin/backtest`; `--data/--strategy/--charges/--risk/--out` stay
   identical. Existing env vars (`ARTH_DATA`, `ARTH_TICKS`, …) keep working.
4. **Explicit exit codes.** `0` = success, `1` = error, `2` = **REJECT**
   verdict (a valid cost-aware outcome, per the backtest convention).
5. **Back-compat shims.** `scripts/*.sh` remain as thin wrappers delegating to
   `arth`, so habits and CI keep working.

## Entry point

```
bin/arth                    # executable, shebang: /usr/bin/env python3
```

Reachable as `./bin/arth` from the repo root or as `arth` after `PATH`
addition. Global flags apply to *every* command:

| Flag | Meaning |
|------|---------|
| `-h, --help` | full command tree |
| `-v, --verbose` | print the underlying commands being run |
| `-q, --quiet` | suppress non-essential output (JSON commands run clean) |
| `--root DIR` | repo root override (default: auto-detected from the script) |
| `--version` | version from git + CHANGELOG |

## Command tree

```
arth
├── build            Compile the C++ engine + tools + tests
├── test             Run tests (all | cpp | python | typescript)
├── doctor           Describe the platform (self-checks, config, data)
├── data
│   ├── generate     Synthetic market feed (deterministic, seeded)
│   └── info         Summarize an existing NDJSON feed
├── research         Cost-aware edge study (Python tier)
├── backtest         Cost-aware engine backtest (C++ tier)
├── paper
│   ├── start        Paper engine → live snapshot
│   ├── stop         Stop a running paper engine
│   └── status       Paper engine & snapshot state
├── dash
│   ├── start        Dashboard server (WS :8787, REST :8788)
│   ├── stop         Stop the dashboard server
│   └── status       Dashboard liveness
├── livefeed
│   ├── start        Unofficial NSE/BSE quote tap → NDJSON (data/live/feed.ndjson)
│   ├── stop         Stop a running livefeed
│   └── status       Livefeed pid + feed line count
├── kill             Emergency stop: trip kill switch + stop processes
├── db
│   ├── up           Start Postgres (docker compose up -d db)
│   ├── init         Apply schema + seed
│   ├── psql         Open an interactive psql shell
│   ├── status       Container + health + row counts
│   └── down         Stop Postgres
├── backup           Timestamped tarball of config/sql/docs/sources
├── config
│   ├── list         Enumerate available charges/strategies/risk configs
│   ├── show         Pretty-print a config
│   └── validate     Structural validation of charge/strategy/risk JSON
├── demo             End-to-end walkthrough (research → backtest → verdict)
└── version          Version + platform summary
```

---

## Command reference

### `arth build`

Compile the C++ core (`make` in `cpp/`). Mirrors `scripts/build.sh`.

```
-c, --clean          make clean first
-j, --jobs N         parallel jobs (default: nproc)
--no-tests           build engine + tools only (skip test targets)
```

Default: full build (engine, tools, tests) → `cpp/bin`.

### `arth test`

```
tier (positional)    all (default) | cpp | python | typescript
-c, --category       cpp: unit | property | all
-k, --grep T         cpp: run only tests matching T (passes through to run_tests)
```

Runs each tier and fails if any is red. `--grep` lets you run a single test
during development (`arth test cpp -k momentum`).

### `arth doctor`

Environment + platform self-check. Prints a report and exits non-zero if a
*required* check fails. Checks:

- toolchain (`clang++`, `make`), Python 3, `node`/`npm`, `docker` (optional)
- build artifacts present (or instruct to `arth build`)
- venv present (or instruct how to create it)
- data file exists / configs parse (`arth config validate`)

```
--json                 machine-readable report
```

### `arth data generate`

Synthetic feed. Wraps `cpp/bin/gen-market-data`.

```
--out PATH             default: data/raw/market.ndjson
--days N               default: 1
--ticks N              default: 300   (per symbol per day)
--seed N               default: 42
```

### `arth data info`

Inspect an NDJSON feed without running anything: symbol count, ticks per
symbol, time span, first/last timestamp, number of trade prints.

```
--data PATH            default: data/raw/market.ndjson
--json
```

### `arth research`

Cost-aware edge study. Wraps `python/research/run_research.py`.

```
--data PATH            default: data/raw/market.ndjson
--charges PATH         default: config/charges/india/2026-04-01/equity_intraday.json
--lookback N           default: 40
--entry-th F           default: 0.6
--qty N                default: 100
--symbols SYM...       default: all symbols present in the feed
--json                 structured verdict (for scripting)
```

Exit code: `0` APPROVE, `2` REJECT.

### `arth backtest`

The cost-aware engine backtest. Wraps `cpp/bin/backtest` with identical flags.

```
--data PATH            required (unless ARTH_DATA)  default: data/raw/market.ndjson
--strategy PATH        required (unless ARTH_STRATEGY)  default: config/strategies/momentum_v3.json
--charges PATH         required (unless ARTH_CHARGES)   default: config/charges/india/2026-04-01/equity_intraday.json
--risk PATH            default: config/risk/risk.json
--out DIR              default: data/backtests/run_<timestamp>
--capital PAISE        initial capital
--tax F                tax provision rate
--buffer PAISE         risk buffer
--latency-base-us N    base venue latency
--latency-jitter-us N  jitter bound
--drop-prob F          probability of a dropped/retried submission
--participation F      matching participation rate
--seed N
--no-flatten           skip EOD flatten
--json                 parse the summary into a clean single JSON object
```

Exit code: `0` net-after-tax > 0, `2` **REJECT**, `1` error. With `--json`,
the verdict/reasons are printed as one JSON document on stdout (artifacts still
land in `--out`).

### `arth paper start|stop|status`

Python paper engine + dashboard snapshot.

```
start:
  --data PATH          default: data/raw/market.ndjson
  --charges PATH       default: config/charges/india/2026-04-01/equity_intraday.json
  --capital PAISE      default: 1000000
  --sleep-ms N         throttle between replays (0 = as fast as possible)
  --no-dash            run engine only, do not start the dashboard
  --daemon             detach (background); pid tracked in data/live/paper.pid
stop:                  SIGTERM the tracked paper pid (and dash if --with-dash)
status:                pid alive?, snapshot mtime newer than 60 s?
```

### `arth dash start|stop|status`

TypeScript dashboard server.

```
--port N               WS/REST base port (default 8787; REST = port+1)
--snapshot PATH        data/live/snapshot.json
--daemon               background; pid tracked in typescript/.dash.pid
```

### `arth livefeed start|stop|status`

Unofficial live-quote tap for the paper tier (NO broker keys, NO exchange
websockets — civic/community REST endpoints, poll-throttled). Normalizes every
quote into the platform NDJSON contract (`ts/sym/b/a/p/pq`, integer paise) and
appends to `data/live/feed.ndjson`; unchanged prices are deduped (a `# hb`
heartbeat marks liveness). `arth paper start --data data/live/feed.ndjson`
consumes it directly.

```
--exchanges NSE,BSE   default $ARTH_EXCHANGES or BSE
--symbols A,B         default: momentum_v3 strategy symbol set
--out PATH            dest feed (default data/live/feed.ndjson)
--interval SECONDS    poll cadence (default config/feeds/live.json)
--check               one poll per exchange, print, exit — no daemon
--daemon              background; pid tracked in data/live/livefeed.pid
```

Endpoints and symbol→BSE-scripcode map live in `config/feeds/live.json`. The
BSE source is verified reachable from non-India networks; NSE normally requires
Indian egress (community API with a browser-like session bootstrap) and is
unverifiable from this environment.

### `arth kill`

Emergency stop. Wraps `scripts/emergency-kill.sh`: **first** writes
`/tmp/arth/kill` (trips the engine kill switch), **then** kills paper/dash/
backtest processes. Always safe to re-run.

### `arth db`

Postgres accounting ledger via docker compose.

```
up                   docker compose up -d db (waits for healthy)
init                 apply sql/schema.sql then sql/seed.sql
psql [ARGS...]       interactive shell (docker compose exec -T db psql ...)
status               healthy?, rows per table, latest ledger ts
down                 docker compose down
```

### `arth backup`

Wraps `scripts/backup.sh` (config, sql, scripts, docs, python sources,
typescript sources → timestamped tarball).

```
--out DIR            default: backups/
--list               list existing backups instead of creating one
```

### `arth config list|show|validate`

Human-visible config surfacing (the engine still reads JSON directly).

```
list                 three groups: charges / strategies / risk — prints paths
show PATH            pretty-printed JSON (accepts .yaml too)
validate PATH        structural checks: required keys, int/float/finite,
                     symbol sets, class names registered in the strategy
                     registry, charge fields non-negative
```

`validate` is the piece that saves you from a confusing runtime
`unknown strategy class` error.

### `arth demo`

Runs `run_demo.sh` in one step and prints the verdict table at the end.

### `arth version`

```
arth 0.4.0  (commit ac94793, main)
tiers: cpp 4113 checks · python 16 tests · typescript clean
```

---

## Consistency rules

- **Environment overrides** win over defaults but lose to explicit flags:
  `ARTH_DATA`, `ARTH_STRATEGY`, `ARTH_CHARGES`, `ARTH_RISK`, `ARTH_OUT`,
  `ARTH_DAYS`, `ARTH_TICKS`, `ARTH_SEED`, `ARTH_CAPITAL`, `ARTH_SLEEP_MS`,
  `ARTH_PORT`, `JOBS`.
- **Exit codes everywhere:** `0` success · `1` error · `2` REJECT verdict ·
  `3` environment prerequisite missing (`doctor` only).
- **Determinism:** `data generate` and `backtest` are fully seeded; identical
  flags + seed ⇒ identical artifacts.
- **No accidental execution:** anything that can destroy state
  (`kill`, `db down`, `clean`) prints what it will do and requires the same
  confirmation only `--force`/`-y` skips (never for `kill`).
- **JSON mode:** every reporting command (`doctor`, `data info`, `research`,
  `backtest`, `paper status`, `dash status`, `db status`, `version`) accepts
  `--json`.

## Implementation plan

| Piece | File | Notes |
|-------|------|-------|
| Launcher | `bin/arth` | `argparse` tree; adds repo root + `python/` to `sys.path` |
| Commands | `python/cli/commands/{build,test,doctor,data,research,backtest,paper,dash,livefeed,kill,db,backup,config,demo,version}.py` | each ~1 subparser; reuse helpers |
| Helpers | `python/cli/util.py` | run subprocess with verbose/quiet, resolve env-override paths, exit-code mapping, pid files, json out |
| Config validation | `python/cli/config_validate.py` | loads JSON/YAML (hand-rolled minimal YAML or reuse `pyyaml` **if venv exists**, else JSON-only with a warning) |
| Tests | `python/tests/test_cli.py` | smoke: `--help`, `doctor`, `data info --json`, `backtest --help`, exit-code mapping, config validate |
| Shims | `scripts/*.sh` | rewrite to `exec "$ROOT/bin/arth" <cmd> "$@"` (behavior preserved) |

Design rule: the CLI **never re-implements platform logic** — it discovers and
drives what already exists (binaries, Python modules, npm, docker). Logic stays
in the tiers; the CLI is just a well-scoped facade.

## Example sessions

```bash
# fresh checkout → green platform
./bin/arth build && ./bin/arth test

# iterate on a strategy idea
./bin/arth data generate --ticks 3000 --days 3 --seed 7 --out data/raw/long_run.ndjson
./bin/arth research --data data/raw/long_run.ndjson --lookback 20 --entry-th 0.6
./bin/arth backtest --data data/raw/long_run.ndjson --strategy config/strategies/momentum_v3.json

# ops
./bin/arth db up && ./bin/arth db init && ./bin/arth db status
./bin/arth livefeed start --exchanges BSE --symbols TCS,RELIANCE --check
./bin/arth livefeed start --exchanges NSE,BSE --daemon
./bin/arth paper start --data data/live/feed.ndjson
./bin/arth dash status
./bin/arth kill
./bin/arth backup
```