# Security Policy

## Supported versions

| Version | Supported          |
|---------|--------------------|
| 0.4.x   | ✅ Latest           |
| < 0.4   | ⚠️ Fixes on request |

This project is under active development and unversioned releases are common;
in practice, only the `master` branch is supported. Security fixes land on
`master` and are described in [CHANGELOG.md](CHANGELOG.md).

## Reporting a vulnerability

**Do not open a public issue for a security problem.**

Report privately to the maintainers by emailing the repository owner (see the
copyright holder in [LICENSE](LICENSE)). Please include:

- Affected component and file/line if known (`cpp/`, `python/`, `typescript/`,
  `sql/`, `scripts/`).
- A description of the issue and its impact.
- A minimal reproduction, if you have one.

You can expect an acknowledgment within **48 hours** and a fix plan within a
week. We ask that you do not disclose the issue publicly until a fix is
released.

## Security posture of this project

This is a **research and backtesting platform**, not a live-money execution
system. Even so, treat the following as core security assumptions:

- **Money arithmetic is integer.** All accounting is int64 paise; float
  drift or float-to-money reconstruction at JSON boundaries is a correctness
  vulnerability (see `finalize_report` history and the `*_paise` convention).
- **No secrets in the repository.** Never commit API keys, broker credentials,
  or passwords. Config files must stay template-only.
- **Kill switch.** `scripts/emergency-kill.sh` writes `/tmp/arth/kill`, which
  the risk engine polls before approving any order. A running engine must be
  able to lose its feed without ever trading on stale/rogue data.
- **Input is trusted only after validation.** Market-data NDJSON, charge and
  strategy JSON, and risk configs are parsed defensively; malformed lines are
  skipped, never reinterpreted.
- **The dashboard is for local operations.** The WS/REST server binds
  `localhost` for local control; do not expose it to untrusted networks
  without adding authentication and TLS.
- **The Postgres DB is a ledger.** Never `UPDATE`/`DELETE` ledger or
  `round_trips` rows to “fix” P&L — append corrective entries instead
  (immutability is a feature).

## Disclosure

We coordinate disclosure with the reporter. Typically: a private fix + a
[CHANGELOG](CHANGELOG.md) entry first, then public mention once patched, with
credit to the reporter if desired.