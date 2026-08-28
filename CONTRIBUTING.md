# Contributing to ARTH

Thanks for wanting to help. ARTH is a small, three-tier codebase that treats
**correctness of money arithmetic** and **cost realism** as its two most
important properties. Bugs that lose money to fees, slippage, or float drift
are the platform’s worst enemy — please keep that lens on in every change.

By contributing you agree to follow our [Code of Conduct](CODE_OF_CONDUCT.md)
and the [MIT License](LICENSE) terms.

---

## Table of contents

- [Development environment](#development-environment)
- [Building & testing](#building--testing)
- [Code conventions](#code-conventions)
  - [Money](#money)
  - [C++](#c)
  - [Python](#python)
  - [TypeScript](#typescript)
  - [Configs](#configs)
- [What to work on](#what-to-work-on)
- [Pull request process](#pull-request-process)
- [Commit guidelines](#commit-guidelines)

---

## Development environment

Repo-relative paths assume you are at the repository root.

```bash
# C++ core (clang++ only; no cmake, no network)
./scripts/build.sh

# Python research/paper tier
cd python
python3 -m venv .venv
.venv/bin/pip install numpy pandas pyyaml websockets
cd ..

# TypeScript dashboard
cd typescript
npm install
npm run typecheck
cd ..
```

## Building & testing

Every change must keep **all three tiers green**:

| Tier | Command | Expected |
|------|---------|----------|
| C++ | `./scripts/test.sh` | `4113 checks, 0 failures` (or your build + new tests) |
| Python | `cd python && .venv/bin/python -m pytest -q` | `16 passed` (or more) |
| TypeScript | `cd typescript && npm run typecheck` | exit 0, no output |

Rules:

1. **Bug fixes require a regression test.** If you fix a bug, the test that
   would have caught it must land in the same pull request. See
   `cpp/tests/unit/test_hardening.cpp` for the pattern (each fix has a named
   `TEST(...)`).
2. **Behavior-preserving refactors require the full suite green** to prove
   nothing moved.
3. A backtest that returns `REJECT` is *not* a failure — add a follow-up if a
   change flips a verdict unexpectedly, but don’t “fix” REJECT.

## Code conventions

### Money

This is the single most important rule in the repo.

- **All monetary values are `int64` paise** (₹0.01 = 1 paise).
- Floats never enter accounting. Conversions from/back are done only at
  display or JSON boundaries, and only through `llround`.
- Saturating arithmetic: use `mul_money`; a naive `a * b` that can overflow is
  a bug.
- Never emit a rupees `double` where an upstream consumer will reconstruct
  money from it (see the `*_paise` suffix convention in trade JSON).

### C++

- C++17, `-Wall -Wextra` clean (the build enforces it).
- Headers in `cpp/include/arth/`, implementations in `cpp/src/`, tests in
  `cpp/tests/`. New headers/sources added to the Makefile’s `SRC` list.
- Prefer abstractions at dependency boundaries (`IPortfolio`, `IMarketGuard`,
  `IBroker`, `IStrategy`); depend on interfaces, not concretes.
- New strategies self-register with `StrategyRegistry` — do **not** add an
  `if/else` to the factory.
- Shared state that three strategies need is extracted, not copied
  (see `PositionTracker`).
- No dead code: only export what is consumed. A removed API is the happy path.

### Python

- `from __future__ import annotations` at the top of modules.
- Money stays integer paise; mirror the C++ accounting semantics exactly
  (see `api/paper_ledger.py` and `cpp/src/accounting/portfolio.cpp`).
- Composition root only in entrypoints (`run_paper.py`, `run_research.py`) —
  logic lives in `api/*`, `research/*`.

### TypeScript

- Domain types live in `typescript/src/types.ts`; only export what is used.
- Run `npm run typecheck` (strict) before pushing.

### Configs

- The C++ engine reads **JSON**. YAML is the human-facing mirror.
- Keep them in lockstep under `config/<tier>/{*.json,*.yaml}`.

## What to work on

Good starting points:

- Anything under `data/`, `docs/`, or a stale README.
- An uncovered edge in the cost model or trade gate (add a test first!).
- Hardening the simulator or paper tier toward parity with the C++ engine.
- Removing dead code / unused exports (with the suite green afterwards).

Before starting, [open an issue](https://github.com/anomalyco/opencode/issues)
so work isn’t duplicated — or pick an existing one.

## Pull request process

1. **Branch.** Work on a descriptively named branch
   (`fix/trade-gate-slippage`, `feat/portfolio-dip`, …).
2. **One logical change per PR.** Small PRs review faster and are easier to
   revert.
3. **Keep it green.** Run all three tiers before pushing.
4. **Describe.** In the PR body: what changed, why, how it was verified, and
   (for bugs) the regression test that now covers it.
5. **Review.** Address feedback; keep history linear via rebase when asked.
6. **Merge.** The maintainer merges after review and CI are clean.

## Commit guidelines

Commit messages follow the repo’s existing style — a short, imperative
subject line (up to ~72 chars), optionally followed by a body describing the
*why*, not the *what*:

```
Fix trade gate to charge spread slippage once, not twice

The gate previously levied slippage on both the entry and exit leg of the
mid projection, inflating costs. Charge it on the entry projection only;
add a regression test that pins the total to the expected amount.
```

Good subjects from history:

- `Harden platform: fix cost/risk correctness bugs, config-driven risk, add regression tests`
- `Refactor across tiers: dead code removal, SOLID layering, infra hardening`

Never commit build artifacts (`.o`, `.d`, `bin/`, `.venv/`, snapshots) — they
are gitignored. Never commit secrets or API keys.