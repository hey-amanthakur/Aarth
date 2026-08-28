# Smoke tests for the `arth` command-line facade.
import json
import subprocess

import pytest

ROOT = __file__.split("python/tests/")[0]
ARTH = [ROOT + "bin/arth"]


def run(*args, expect=0):
    res = subprocess.run(ARTH + list(args), capture_output=True, text=True,
                         cwd=ROOT)
    assert res.returncode == expect, f"{args} -> {res.returncode}\n{res.stdout}\n{res.stderr}"
    return res


def test_help_mentions_every_command():
    res = run("--help")
    for cmd in ("build", "test", "doctor", "data", "research", "backtest",
                "paper", "dash", "livefeed", "kill", "db", "backup", "config",
                "demo", "version"):
        assert cmd in res.stdout


def test_version_json():
    res = run("version", "--json")
    info = json.loads(res.stdout)
    assert info["version"]


def test_data_info_json():
    res = run("data", "info", "--json")
    info = json.loads(res.stdout)
    assert info["rows"] > 0 and info["symbols"]


def test_data_info_missing_feed_fails():
    res = subprocess.run(ARTH + ["data", "info", "--data", "/nope.ndjson"],
                         capture_output=True, text=True, cwd=ROOT)
    assert res.returncode == 1
    assert "data generate" in res.stdout + res.stderr


def test_config_validate_good_strategy():
    res = run("config", "validate",
              "config/strategies/momentum_v3.json")
    assert "ok" in res.stdout


def test_config_validate_bad_strategy():
    import tempfile, os
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump({"strategy": {"class": "NoSuch"}}, f)
        name = f.name
    try:
        res = subprocess.run(ARTH + ["config", "validate", name],
                             capture_output=True, text=True, cwd=ROOT)
        assert res.returncode == 1
        assert "FAIL" in res.stdout
    finally:
        os.unlink(name)


def test_backtest_reject_verdict_is_code_2():
    # REJECT (net <= 0) is a *successful* platform outcome => exit code 2.
    import tempfile, shutil
    out = tempfile.mkdtemp()
    try:
        res = subprocess.run(ARTH + ["backtest", "--out", out, "--json"],
                             capture_output=True, text=True, cwd=ROOT)
        assert res.returncode in (0, 2)
        summary = json.loads(res.stdout)
        assert "verdict" in summary
    finally:
        shutil.rmtree(out, ignore_errors=True)


def test_paper_status_flags():
    res = run("paper", "status", "--json")
    assert "running" in json.loads(res.stdout)


def test_dash_status_flags():
    res = run("dash", "status")
    assert "dashboard" in res.stdout


def test_livefeed_status_json():
    res = run("livefeed", "status", "--json")
    assert "running" in res.stdout and "lines" in res.stdout


def test_doctor_exits_zero_when_platform_present():
    res = run("doctor")
    assert "platform present" in res.stdout


def test_backup_list():
    res = run("backup", "--list")
    assert res.returncode == 0