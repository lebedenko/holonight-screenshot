"""Run a QtTest session matrix outside CTest, keeping all diagnostic evidence."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
BUS = ["dbus-run-session", f"--config-file={HERE.parent}/fixtures/dbus-session.conf", "--"]
# QtTest can append a diagnostic containing parentheses after the data tag.
RESULT = re.compile(r"^(PASS|FAIL!|QFATAL|SKIP|XPASS|BPASS|BFAIL)\s*: \S+::(\w+)\((.*?)\)(?:\s|$)")


def discover(exe, out, env):
    listings = {}
    for option in ("functions", "datatags"):
        result = subprocess.run([*BUS, exe, "-" + option], env=env, capture_output=True, timeout=120)
        (out / option).write_bytes(result.stdout)
        (out / (option + ".stderr")).write_bytes(result.stderr)
        result.check_returncode()
        listings[option] = result.stdout.decode().splitlines()

    functions = [line.removesuffix("()") for line in listings["functions"]]
    if not functions or len(set(functions)) != len(functions):
        raise ValueError("Empty or duplicate functions")
    rows = {fn: [] for fn in functions}
    for line in listings["datatags"]:
        _, fn, *tag = line.split(" ", 2)
        rows[fn].append(tag[0] if tag else "")
    if any(not tags or len(set(tags)) != len(tags) for tags in rows.values()):
        raise ValueError("Missing or duplicate data tags")
    return rows


def run(exe, folder, env, selection, expected, timeout):
    folder.mkdir()
    command = [str(exe), *selection]
    env = dict(env, TSAN_OPTIONS=f"halt_on_error=0:log_path={folder}/report")
    request = dict(command=command, folder=str(folder), timeout=timeout)
    env["SESSION_REQUEST"] = json.dumps(request)
    debugger = ["gdb", "-nx", "-batch", "-iex", "set debuginfod enabled off",
                "-ex", f"source {HERE / 'watch_session.py'}"]
    start = time.monotonic()
    with (folder / "debugger.log").open("wb") as log:
        result = subprocess.run([*BUS, *debugger], env=env, stdout=log, stderr=subprocess.STDOUT)
    elapsed = round(time.monotonic() - start, 3)
    status = folder / "status.json"
    process = json.loads(status.read_text()) if status.exists() else {}
    output = (folder / "qt.log").read_text(errors="replace") if (folder / "qt.log").exists() else ""
    rows = {}
    for line in output.splitlines():
        match = RESULT.match(line)
        if match:
            outcome, fn, tag = match.groups()
            rows[fn + ":" + tag] = outcome
    missing = [row for row in expected if row not in rows]
    failures = [row for row, outcome in rows.items() if outcome != "PASS"]
    reports = sorted(p.name for p in folder.glob("report.*"))
    issues = []
    if not process or process.get("attachment_failed"):
        issues.append("debugger failure")
    if process.get("timeout"):
        issues.append("timeout")
    if failures:
        issues.append("QtTest failure")
    if reports:
        issues.append("sanitizer report")
    if process.get("exit") == 66:
        issues.append("sanitizer exit")
    if result.returncode:
        issues.append("nonzero exit")
    if missing:
        issues.append("incomplete")
    summary = dict(request, **process, elapsed=elapsed, wrapper_exit=result.returncode,
                   expected=expected, rows=rows, missing=missing, failures=failures,
                   reports=reports, issues=issues)
    (folder / "result.json").write_text(json.dumps(summary, indent=2) + "\n")
    print(folder.name, result.returncode, elapsed, len(expected) - len(missing),
          "/", len(expected), ", ".join(issues) or "clean", flush=True)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path, help="new directory for reports and logs")
    parser.add_argument("--test", choices=["session", "color-picker"], default="session")
    parser.add_argument("--function", action="append", help="isolate selected functions only")
    parser.add_argument("--function-timeout", type=int, default=120)
    args = parser.parse_args()
    if args.function_timeout < 1:
        parser.error("Expected a positive timeout")
    out = args.output.resolve()
    out.mkdir(parents=True)
    exe = args.build.resolve() / "tests" / (args.test + "-test")
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QPA_PLATFORMTHEME="",
               QT_QUICK_CONTROLS_HOVER_ENABLED="1", DEBUGINFOD_URLS="",
               TSAN_OPTIONS=f"halt_on_error=0:log_path={out}/discovery.report")
    rows = discover(exe, out, env)
    selected = args.function or list(rows)
    if not selected or len(set(selected)) != len(selected) or not set(selected) <= rows.keys():
        parser.error("Expected a nonempty selection of distinct discovered functions")

    def expected(functions):
        return ["initTestCase:", *(f"{fn}:{tag}" for fn in functions for tag in rows[fn]),
                "cleanupTestCase:"]

    results = []
    if not args.function:
        results.append(run(exe, out / "complete", env, [], expected(selected), 600))
    for fn in selected:
        result = run(exe, out / fn, env, [fn], expected([fn]), args.function_timeout)
        results.append(result)
        for index, tag in enumerate(rows[fn]):
            row = f"{fn}:{tag}"
            if row in result["missing"]:
                results.append(run(exe, out / f"{fn}-retry-{index}", env,
                                   [row if tag else fn], ["initTestCase:", row, "cleanupTestCase:"],
                                   args.function_timeout))
    (out / "matrix.json").write_text(json.dumps(results, indent=2) + "\n")
    return int(any(result["issues"] for result in results) or any(out.glob("discovery.report.*")))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
