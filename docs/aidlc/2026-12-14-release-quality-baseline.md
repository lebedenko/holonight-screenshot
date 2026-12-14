# HoloNight Screenshot 0.1.0 local quality baseline

Status: Verified

## Inception

Run milestone 1 of the approved release plan. Record the local quality checks
and classify any failures. Validate the desktop launchers in the staged
installation.

### Acceptance criteria

- [x] Record results for the local tests, integration, Clazy, Cppcheck,
  ASan/UBSan, and Valgrind.
- [x] Validate both staged desktop launchers during integration.

## Construction

- [x] Run desktop-file-validate on the installed Screenshot and Color Picker
  desktop files in [the staged-install script](../../scripts/ci/integration.sh).
  The pinned Acceptance image already provides desktop-file-validate.
- [x] Keep the existing Acceptance workflow and job.

## Verification and handoff

| Check | Result |
| --- | --- |
| `task test` | Passed all 10 CTest entries. |
| `task check:integration` | The local pinned container reached the format gate on both runs. Clang Format 23.1.5 reported existing violations in [the session tests](../../tests/session_test.cpp) around lines 2284 and 2862–2864. The gate exited before the staged-install step. The initial sandboxed attempt could not reach Docker and its credential helper. |
| `QT_QPA_PLATFORM=offscreen CMAKE_BUILD_PARALLEL_LEVEL=4 bash scripts/ci/integration.sh` | Passed on the host. Both staged desktop files passed validation, all eight installed-consumer tests passed, Screenshot printed its help, and Color Picker's shared libraries resolved. |
| `task clazy` | Failed on five existing `clazy-range-loop-detach` diagnostics in [the session tests](../../tests/session_test.cpp) at lines 2001, 2002, 2259, 2260, and 2291. The loops iterate mutable Qt lists returned by `findChildren()` and `childItems()`. |
| `task cppcheck` | Passed. |
| `task asan-ubsan` | Passed all 10 CTest entries outside the sandbox. In the sandbox, LeakSanitizer failed because process tracing was unavailable. |
| `task valgrind` | Initially blocked at startup by missing debug symbols for the host glibc loader. After fetching the symbols from Arch debuginfod, all test assertions passed. Capture, editor, and region reported zero Memcheck errors. PNG output reproduced a `waitid(infop)` unaddressable-byte diagnostic in Qt 6.12.1's subprocess path during `PngOutputTest::helperFailures`. Memcheck returned an error and reported zero definitely or indirectly lost bytes. |
| `task license-check`, `bash -n scripts/ci/integration.sh`, and `git diff --check` | Passed. |

The [quality remediation](2026-12-14-release-quality-remediation.md)
records the formatting and Clazy fixes and the verified Memcheck suppression.
On December 14 the pinned `task check:integration` rerun passed all ten CTest
entries, both staged desktop launcher validations, and all eight
installed-consumer tests. Screenshot printed its help and Color Picker's
shared libraries resolved. An earlier attempt that overlapped a profiling
build reached the CTest suite but failed three timing-sensitive assertions
in `region-overlay`. The successful retry required no test changes.

ShellCheck follows when the source installer is added during packaging.
Hosted Acceptance, branch protection, and release changes are later milestones.
