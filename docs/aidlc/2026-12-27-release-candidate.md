# M14 — Release candidate

Status: Verified

## Inception

Prepare local v0.2.0 assets without publication. Preserve standalone Qt support, public APIs and configuration defaults.

### Acceptance criteria

- [x] The executable and generated exact-version Capture metadata report 0.2.0.
- [x] Pass quality gates, including sanitizers and staged consumption.
- [x] Verify both archives, checksums, runtime, capture, downstream use, reinstallation and removal.

## Construction

- [x] Update the CMake project version and [release notes](../releases/v0.2.0.md).
- [x] Document ownership of the Color Picker notification watcher. The pinned analyzer flagged a leak at the end of notifyCopied. The stack-owned Picker destroys the watcher through Qt child ownership. Apply the same local NewDeleteLeaks annotation as the Screenshot notification code. No runtime change.
- [x] Commit locally and build both packages from the same revision.

## Verification and handoff

- All 12 targets passed with task test. task qml-lint, task format-check and task license-check passed.
- The first sanitizer run completed all 93 session checks but exceeded the 90-second process timeout during shutdown under concurrent load. Further concurrent runs also timed out. On a quiet host, unmodified task asan-ubsan passed all 12 targets with session finishing in 70.01 seconds. task check:integration passed all 12 in-tree and 9 installed-consumer targets, Clang analysis, desktop validation and exact-version checks after the ownership annotation.
- An extra software-rendered Fusion run with shorter ASan allocation traces completed in time but expected a single line for the Annotation Box title. Identical focused tests linked with the original d384ffd and updated QML both produced two lines. Keep title geometry unchanged. The normal suite uses the default style.
- [Editor checks](2026-12-27-rail-targets.md) include fractional-scale headless Wayland. The [performance report](../performance-v0.2.0.md) details decoded output checks and the compositor repaint race.
- Outstanding physical checks include fractional-scale multi-monitor pointer travel, keyboard focus and live appearance changes on hardware, and hardware GPU frame pacing.

### Candidate and artifacts

The release source is local commit `9f9f5639230018bfe43d4add89d1b0b461778434`.
Verification documentation follows separately so the archived commit stays immutable.
No tag, push, release draft or publication was made.

- Generated the archive and recipe with `scripts/package-release.sh` and built the Arch package using native `makepkg`. The Git archive commit ID matched. The extracted executable and exact-version CMake metadata both reported 0.2.0.
- Local assets are in `build/rc/assets/`. Both entries passed `sha256sum -c SHA256SUMS`.

| Artifact | SHA-256 |
| --- | --- |
| `holonight-screenshot-0.2.0-1-x86_64.pkg.tar.zst` | `0056c51105e6fe42496b59f2acd0eda2f9755fed2b1b77f4ee6954bbb6e3c650` |
| `holonight-screenshot-0.2.0.tar.gz` | `3ab18d81ceec539793bc4887d29f7b8a19a8e003a285e103d3ac10f3c1341be3` |

The direct run of `bash scripts/ci/check-release-assets.sh build/rc/assets` exited 0. Disposable Arch containers verified runtime dependencies, icons, version metadata, a mapped launcher, an 800 × 600 headless Sway PNG, pacman removal and all nine installed-consumer tests. The source archive installed twice and reported 0.2.0. The installer preserved a working installation on build failure, retained a modified desktop file on uninstall and refused to overwrite an unmanaged executable.
