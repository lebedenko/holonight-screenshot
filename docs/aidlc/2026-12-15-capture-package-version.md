# Install exact-version metadata for the Capture package

Status: Verified

## Inception

Install a CMake package version file for consumers of the Capture target.

### Acceptance criteria

- CMake accepts the project version and rejects a different patch version.
- The staged downstream build still finds the package without a version and
  links to `HolonightScreenshot::Capture`.
- The Arch package installs and removes the version file.

## Construction

- The [top-level CMake build](../../CMakeLists.txt) generates and installs the
  version file with `ExactVersion` compatibility.
- The [staged configure fixture](../../tests/fixtures/package-version/CMakeLists.txt)
  checks the project version and a different patch version against the staged
  prefix.

## Verification and handoff

- `bash scripts/ci/integration.sh` accepted 0.1.1, rejected 0.1.0, and built
  the unversioned consumer against the staged Capture target. All 9 installed
  consumer tests passed.
- `makepkg --noconfirm` built the x86_64 candidate from the working tree.
  `pacman -Qlp` listed the installed config version file.
- `scripts/ci/check-release-assets.sh build/post-release-hardening/arch-candidate/assets --runtime-only`
  passed inside the disposable Arch container. Pacman installed and removed
  the version file, and Screenshot mapped its launcher and captured a valid
  800 × 600 PNG on headless Sway.
- `git diff --check` passed.
