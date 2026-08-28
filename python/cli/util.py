# ARTH command-line facade: shared helpers.
from __future__ import annotations

import json
import os
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

ROOT: str = ""


_VERBOSE = False
_QUIET = False


def set_root(path: str) -> None:
    global ROOT
    ROOT = path


def set_verbosity(verbose: bool, quiet: bool) -> None:
    global _VERBOSE, _QUIET
    _VERBOSE = verbose
    _QUIET = quiet


def verbose_on() -> bool:
    return _VERBOSE


def quiet_on() -> bool:
    return _QUIET


def root() -> Path:
    return Path(ROOT)


def from_root(*parts: str) -> Path:
    return root().joinpath(*parts)


def env_or(flag, envvar: str, default):
    """An explicit flag beats an env override, which beats the default."""
    if flag is not None:
        return flag
    value = os.environ.get(envvar)
    return value if value is not None else default


def python() -> str:
    """Return the repo venv interpreter if present, else system python3."""
    venv = from_root("python", ".venv", "bin", "python")
    if venv.exists():
        return str(venv)
    return shutil.which("python3") or "python3"


def nproc() -> int:
    try:
        return max(1, os.cpu_count() or 4)
    except Exception:
        return 4


class Error(Exception):
    """Raised for user-facing validation/setup problems."""


STDOUT = subprocess.STDOUT


def bg(argv: list[str], *, cwd: Path | None = None,
       stdout=None, stderr=None, stdin=None, env=None) -> subprocess.Popen:
    """Launch a detached (new session) subprocess for daemon use. Must not
    inherit the caller's terminal FDs (redirect stdout/stderr; drop stdin)."""
    return subprocess.Popen(
        argv, cwd=str(cwd) if cwd else None,
        stdout=stdout, stderr=stderr,
        stdin=stdin if stdin is not None else subprocess.DEVNULL,
        start_new_session=True)


def run(argv: list[str], verbose: bool = False, quiet: bool = False,
        cwd: Path | None = None, check: bool = True,
        capture: bool = False, env=None) -> subprocess.CompletedProcess:
    """Run a subprocess. Streams to the terminal unless capture=True.

    On failure (check=True), writes captured stderr/stdout and exits with the
    child's return code."""
    if verbose_on():
        sys.stderr.write("+ " + " ".join(str(a) for a in argv) + "\n")
        sys.stderr.flush()
    res = subprocess.run(argv, cwd=str(cwd) if cwd else None, env=env,
                         stdout=subprocess.PIPE if capture else None,
                         stderr=subprocess.PIPE if capture else None,
                         text=True)
    if check and res.returncode != 0:
        if capture and res.stdout:
            sys.stderr.write(res.stdout)
        if capture and res.stderr:
            sys.stderr.write(res.stderr)
        raise SystemExit(res.returncode)
    return res


def require_command(name: str) -> bool:
    return shutil.which(name) is not None


def ensure(path: Path, msg: str) -> None:
    if not path.exists():
        raise SystemExit(f"error: {msg} (missing: {path})")


def write_pid(path: Path, pid: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f"{pid}\n")


def read_pid(path: Path) -> int | None:
    if not path.exists():
        return None
    try:
        return int(path.read_text().strip())
    except ValueError:
        return None


def pid_alive(pid: int) -> bool:
    if not pid or pid <= 0:
        return False
    try:
        os.kill(pid, 0)
        return True
    except (ProcessLookupError, PermissionError):
        return False


def kill_pid(pid: int) -> bool:
    if not pid_alive(pid):
        return False
    try:
        os.kill(pid, signal.SIGTERM)
        return True
    except Exception:
        return False


def wait_gone(pid: int, secs: float = 5.0) -> bool:
    deadline = time.time() + secs
    while time.time() < deadline:
        if not pid_alive(pid):
            return True
        time.sleep(0.1)
    return not pid_alive(pid)


def json_out(obj) -> None:
    sys.stdout.write(json.dumps(obj, indent=2, sort_keys=True) + "\n")


def emit(text: str) -> None:
    if not _QUIET:
        sys.stdout.write(text)


# Exit codes (documented in docs/CLI.md).
EXIT_OK = 0
EXIT_ERR = 1
EXIT_REJECT = 2
EXIT_ENV = 3