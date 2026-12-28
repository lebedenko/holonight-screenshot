# M15 — Binary Qt dependency correctness

Status: Verified

## Inception

The local v0.2.0 Arch package declared Qt 6.11 for both base and declarative
despite building with 6.12.1. Both programs require Qt_6.12. A compatible
runtime hid the mismatch. Correct future packages and check them before
installation. Leave historical assets, version, application and UI unchanged.

### Acceptance criteria

- [x] Binary minimums track each build module's major.minor automatically.
- [x] Verification rejects the original v0.2.0 package.
- [x] A fresh package passes metadata, ELF and existing release checks.
- [x] Source builds and downstream CMake consumers retain Qt 6.11 support.
- [x] Application behavior and unrelated dependencies remain unchanged.

## Construction

- [x] Derive runtime constraints in [PKGBUILD.in](../../packaging/arch/PKGBUILD.in).
- [x] [Check package metadata and both ELF files](../../scripts/ci/check_qt_dependencies.py)
  offline in both [release modes](../../scripts/ci/check-release-assets.sh).
- [x] Cover version and failure cases in [CI tests](../../scripts/ci/test_qt_dependencies.py)
  and document [binary requirements](../DEVELOPMENT.md#release-packaging).

## Verification and handoff

- `python3 scripts/ci/test_qt_dependencies.py` passed all six tests, including
  simulated Qt 6.11, 6.12 and 6.13 builds, separate module versions, failed
  inspection, invalid metadata and ELF requirements above the declared minimum.
- ShellCheck 0.12.0 passed both changed shell scripts and the recipe with
  the release workflow's `-s bash -e SC2034` recipe options.
- `bash scripts/ci/check-release-assets.sh build/rc/assets --runtime-only`
  passed checksums and exited 1 before installation. Both dependencies declared
  6.11 against build minimums of 6.12. Both executables required 6.12 from base.
- Native `makepkg` used the source archive from `438e34c` and the working
  tree recipe in `build/m15/input`. The build recorded qt6-base 6.12.1-2 and
  qt6-declarative 6.12.1-1. Only their two minimums changed to 6.12 in the
  dependency list. The packaged CMake config and source CMakeLists retain
  Qt 6.11. No native Qt 6.11 toolchain was exercised.
- `bash scripts/ci/check-release-assets.sh build/m15/assets` exited 0. Both
  binaries passed inspection. The launcher mapped under Sway, capture produced
  an 800 × 600 PNG, removal succeeded and all nine installed-consumer tests
  passed. The source install, reinstall, failure and uninstall checks passed.
- `task test` passed all 12 tests outside the sandbox after socket restrictions
  affected the Wayland countdown and session fixtures and the D-Bus picker fixture.
- Local links in all three changed Markdown files and `git diff --check` passed.
  No outstanding acceptance checks.
