"""Run CTest and print ThreadSanitizer reports from its process tree."""

import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory


def main():
    with TemporaryDirectory(prefix="holonight-tsan-") as directory:
        log_prefix = Path(directory) / "report"
        env = dict(os.environ, TSAN_OPTIONS=f"halt_on_error=0:log_path={log_prefix}")
        result = subprocess.run(["ctest", "--preset", "tsan", *sys.argv[1:]], env=env)

        reports = sorted(Path(directory).glob("report.*"))
        for report in reports:
            print(f"\nThreadSanitizer log ({report.name})", file=sys.stderr, flush=True)
            sys.stderr.buffer.write(report.read_bytes())
            sys.stderr.buffer.flush()

        if result.returncode < 0:
            return 128 - result.returncode
        return result.returncode or int(bool(reports))


if __name__ == "__main__":
    sys.exit(main())
