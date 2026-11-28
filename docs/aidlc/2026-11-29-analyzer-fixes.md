# Fix analyzer findings

Status: Verified

## Inception

Resolve the Valgrind, Clazy, and Cppcheck failures recorded in [quality checks](2026-11-29-quality-checks.md) within the existing test and analyzer scope.

### Acceptance criteria

- [x] Clazy and Cppcheck pass with their existing checks enabled for owned code.
- [x] Valgrind passes the four core tests with the existing Memcheck error and leak checks.
- [x] The development test suite passes.

## Construction

- [x] Initialize aggregate members, make capture session state explicitly non-copyable, qualify Qt signal types, and avoid copies or detachments flagged by analysis in [editor and workflow code](../../apps/screenshot/), [capture code](../../src/capture/), and [tests](../../tests/).
- [x] Scope the generated Wayland cast suppression to the build's protocol headers in [quality.py](../../scripts/quality.py).
- [x] Use Qt's fallback hash in the [Valgrind task](../../Taskfile.yml) to avoid SIMD reads past the input tail. [Qt hash implementation](https://github.com/qt/qtbase/blob/dev/src/corelib/tools/qhash.cpp)
- [x] Disable Qt's regex JIT for the PNG output test's file dialog. [Qt regex debugging documentation](https://doc.qt.io/qt-6/qregularexpression.html#debugging-code-that-uses-qregularexpression)
- [x] Suppress the [forkfd capability probe](../../tooling/valgrind.supp) for the PNG output test. The probe calls `waitid` with an invalid file descriptor and a null output pointer. [Qt forkfd implementation](https://github.com/qt/qtbase/blob/dev/src/3rdparty/forkfd/forkfd_linux.c)

## Verification and handoff

- The baseline Memcheck run reproduced a Qt SIMD hash read in Region and a Qt forkfd `waitid(infop)` report in PNG output. Capture and Editor reported zero errors.
- `task check` passed with host Unix socket and glibc debuginfo access. Development Clazy passed, and both the development and ASan/UBSan suites passed all nine tests.
- Memcheck reported zero unsuppressed errors and zero definite or indirect leaks across Capture, Editor, Region, and PNG output. The PNG output run matched the forkfd suppression.
- Cppcheck completed all 22 development and 13 release compilation entries without findings. Release Clazy completed all 13 translation units without findings.
- Formatting, license metadata, and `git diff --check` passed.
