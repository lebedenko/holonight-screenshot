"""GDB Python entry point. Spawn the test here so ptrace sees an ancestor."""

import json
import os
from pathlib import Path
import signal
import subprocess
import time

import gdb


def processes(pid):
    base = Path("/proc") / str(pid)
    try:
        children = (base / "task" / str(pid) / "children").read_text().split()
        yield pid, (base / "exe").readlink(), (base / "maps").read_text()
    except OSError:
        return
    for child in children:
        yield from processes(int(child))


def stacks(pid):
    attached = False
    try:
        gdb.execute(f"attach {pid}")
        attached = True
        gdb.execute("thread apply all bt 35")
        return True
    except gdb.error as error:
        print(f"Stack capture for {pid} failed: {error}", flush=True)
        return False
    finally:
        if attached:
            gdb.execute("detach")


def main():
    request = json.loads(os.environ.pop("SESSION_REQUEST"))
    folder = Path(request["folder"])
    gdb.execute("set pagination off")
    gdb.execute("set confirm off")
    if debug := os.environ.get("SESSION_DEBUG_DIR"):
        gdb.execute(f"set debug-file-directory {debug}")
    with (folder / "qt.log").open("wb") as log:
        child = subprocess.Popen(request["command"], stdout=log, stderr=subprocess.STDOUT,
                                 start_new_session=True)
    deadline = time.monotonic() + request["timeout"]
    snapshot = deadline - min(15, request["timeout"] / 3)
    seen = set()
    failed = timed_out = False
    with (folder / "maps").open("w") as maps:
        while child.poll() is None:
            now = time.monotonic()
            if now >= deadline:
                timed_out = True
                os.killpg(child.pid, signal.SIGKILL)
                break
            for pid, exe, mapping in processes(child.pid):
                for line in mapping.splitlines():
                    if "r-xp" in line and "/" in line:
                        key = (pid, exe, line.split()[-1])
                        if key not in seen:
                            seen.add(key)
                            print(*key, file=maps)
                if now >= snapshot and (pid == child.pid or exe.name.startswith("holonight-")):
                    failed |= not stacks(pid)
            if now >= snapshot:
                snapshot = float("inf")
            time.sleep(0.05)
    code = child.wait()
    status = dict(pid=child.pid, exit=code, timeout=timed_out, attachment_failed=failed)
    (folder / "status.json").write_text(json.dumps(status) + "\n")
    gdb.execute(f"quit {128 - code if code < 0 else code}")


main()
