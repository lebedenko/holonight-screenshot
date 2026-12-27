# M14 — Release candidate

Status: In progress

## Inception

Prepare local v0.2.0 assets without publication. Preserve standalone Qt support, public APIs and configuration defaults.

### Acceptance criteria

- [x] The executable and generated exact-version Capture metadata report 0.2.0.
- [x] Pass quality gates, including sanitizers and staged consumption.
- [ ] Verify both archives, checksums, runtime, capture, downstream use, reinstallation and removal.

## Construction

- [x] Update the CMake project version and [release notes](../releases/v0.2.0.md).
- [x] Document ownership of the Color Picker notification watcher. The pinned analyzer flagged a leak at the end of notifyCopied. The stack-owned Picker destroys the watcher through Qt child ownership. Apply the same local NewDeleteLeaks annotation as the Screenshot notification code. No runtime change.
- [ ] Commit locally and build both packages from the same revision.

## Verification and handoff

- All 12 targets passed with task test. task qml-lint, task format-check and task license-check passed.
- The first sanitizer run completed all 93 session checks but exceeded the 90-second process timeout during shutdown under concurrent load. Further concurrent runs also timed out. On a quiet host, unmodified task asan-ubsan passed all 12 targets with session finishing in 70.01 seconds. task check:integration passed all 12 in-tree and 9 installed-consumer targets, Clang analysis, desktop validation and exact-version checks after the ownership annotation.
- An extra software-rendered Fusion run with shorter ASan allocation traces completed in time but expected a single line for the Annotation Box title. Identical focused tests linked with the original d384ffd and updated QML both produced two lines. Keep title geometry unchanged. The normal suite uses the default style.
- [Editor checks](2026-12-27-rail-targets.md) include fractional-scale headless Wayland. The [performance report](../performance-v0.2.0.md) details decoded output checks and the compositor repaint race.
- Outstanding physical checks include fractional-scale multi-monitor pointer travel, keyboard focus and live appearance changes on hardware, and hardware GPU frame pacing.
