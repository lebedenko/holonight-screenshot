# Extend the native quality gate

Status: Verified

## Inception

Add standalone Clazy, ASan/UBSan, Valgrind, and Cppcheck tasks and run
them after the existing steps in `task check`.

### Acceptance criteria

- [x] Clazy and Cppcheck default to dev, support release, and share owned translation unit filtering.
- [x] ASan and fatal UBSan instrument C and C++ and run all nine offscreen CTest entries in a separate build.
- [x] Valgrind checks the four core dev tests and fails on Memcheck errors and definite or indirect leaks.
- [x] The aggregate gate reuses the dev build and lets all four new checks finish even when one fails.
- [x] The README documents usage, prerequisites, and coverage.

## Construction

- [x] Share compilation database filtering with clang-tidy in [quality.py](../../scripts/quality.py).
- [x] Add the [sanitizer preset](../../CMakePresets.json) and wire the standalone and aggregate [tasks](../../Taskfile.yml).
- [x] Document usage and prerequisites in the [README](../../README.md#code-quality).
- [x] Keep generated Qt MOC includes from interrupting Cppcheck analysis of owned sources.

## Verification and handoff

- `task --dry check` and the four standalone dry runs confirmed task order, default presets, and dev build reuse. Clazy and Cppcheck standalone dry runs selected release with `PRESET=release`, while `check` still selected dev even with that override.
- Checked the dev and release compilation databases. Clang-tidy, Clazy, and Cppcheck selected the same owned entries in each database and omitted generated translation units. A Cppcheck stub verified the Qt model and checks arguments, the filtered database, and failure propagation.
- `task test` passed all nine dev tests with local Unix socket access.
- `task asan-ubsan` built with instrumented C and C++ compilation and executable linking. The initial sandboxed CTest run failed because LeakSanitizer could not inspect its processes and session tests require local sockets. The rerun outside the sandbox passed all nine tests.
- `task --exit-code clazy` returned 1. Clazy promoted the existing unqualified signal argument in `EditorDocument` and other existing warnings to errors.
- The initial sandboxed `task --exit-code valgrind` returned 1 because matching glibc loader debug symbols were unavailable. A Valgrind stub verified the Memcheck options, offscreen environment, and continued execution after a failing test.
- The initial `task --exit-code cppcheck` returned 1 because the executable was missing.
- `task check` passed the original steps and exited 201 after all four new checks finished. Cppcheck failed early with the missing executable, Clazy reported warnings as errors, and the sanitizer run passed all nine tests. Valgrind obtained matching debuginfo outside the sandbox and ran all four tests. Capture and editor reported zero Memcheck errors. Region and PNG output reported errors.
- The standalone `task --exit-code valgrind` rerun outside the sandbox reproduced the Region and PNG output reports and returned 1.
- A second aggregate run with `DEBUGINFOD_URLS=` reproduced the missing-symbol failure for all four Valgrind invocations. Clazy still reported its findings and the sanitizer suite completed with nine passing tests.
- After Cppcheck 2.22.0 was installed, its Qt model hit preprocessor errors in generated `.moc` includes, interrupting analysis of the including sources. The Cppcheck compilation database now omits the CMake autogen include paths. Standalone runs completed all 22 dev and 13 release compilation entries without MOC preprocessor errors. Both returned 1 for warnings and performance findings. Diagnostics also included warnings in Wayland headers included by owned sources.
- With Cppcheck installed, `task check` completed all four additional checks and returned 201. Both CTest suites passed all nine tests. Clazy, Valgrind, and Cppcheck reported findings, and Cppcheck completed all 22 dev entries.
- `git diff --check` passed.
