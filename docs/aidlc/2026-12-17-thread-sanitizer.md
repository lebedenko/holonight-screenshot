# Add an opt-in ThreadSanitizer check

Status: Verified

## Inception

Give developers an opt-in ThreadSanitizer check for the offscreen CTest suite. A clean sanitizer baseline is outside the scope of this change.

### Acceptance criteria

- [x] The task builds instrumented C and C++ sources and registers all 11 tests.
- [x] The task forwards CTest arguments and prints sanitizer reports from tests and their child processes.
- [x] The task preserves CTest failures and fails if a report is collected after a successful CTest run.

## Construction

- [x] Add the [CMake presets](../../CMakePresets.json), [Taskfile entry](../../Taskfile.yml), and [report runner](../../scripts/run-tsan.py).
- [x] Document runtime requirements and exit behavior in the [development guide](../DEVELOPMENT.md).

## Verification and handoff

- `task --list` listed `test:tsan`, and `task --dry test:tsan -- -R '^session$'` showed the filter forwarded to the runner.
- `ctest --preset tsan -N` registered all 11 entries. The compilation database showed TSan and frame pointers on all three C and 46 C++ commands. Ninja had TSan linker flags on 12 executables.
- A temporary CTest stand-in emitted a child-process log and verified argument forwarding and all four combinations of report presence and CTest success or failure.
- `CC=clang CXX=clang++ CMAKE_BUILD_PARALLEL_LEVEL=4 task test:tsan -- -R '^cli$'` built the preset and ran only `cli`. The screenshot child reported a thread leak with `QThread::start` in the stack and exited with status 66. The runner printed the child report and preserved CTest status 8.
- `task test:tsan` outside the sandbox attempted all 11 tests, including the Wayland session and D-Bus color picker. CTest reported nine failures and two timeouts (`region` and `region-overlay`). The runner printed 19 process logs with data-race, lock-order inversion, and thread-leak warnings, and preserved CTest status 8.
- The sandboxed `task test` passed nine tests and failed `session` and `color-picker` with local socket restrictions. Outside the sandbox, `task test` passed all 11 tests.
- `task license-check` and `git diff --check` passed.
