# Arch release runtime dependencies

Status: Verified

## Inception

The 0.1.0 Arch package links to libtomlplusplus.so.3 but declares
tomlplusplus only as a build dependency. The development image already
supplies it, so testing there cannot catch the missing package dependency.

### Acceptance criteria

- [x] The 0.1.0 control passes checksum verification and reaches the installed
  executable check, which reports unresolved libtomlplusplus.so.3.
- [x] A native Arch package rebuilt from the fix pulls in tomlplusplus and
  resolves the shared libraries of both installed executables.
- [x] The installed Screenshot launcher maps as an unprivileged user in
  headless Sway and the CLI exports a decodable 800 × 600 PNG.
- [x] Pacman removes both executables and desktop entries and preserves an
  unrelated sentinel. The existing installed consumer and source installer
  checks also pass for the rebuilt downloads.

## Construction

- [x] Move tomlplusplus into the Arch runtime dependencies.
- [x] Add a clean Arch runtime lane before the development checks.

## Verification and handoff

- ShellCheck 0.11.0 passed for the release scripts, installer entry point, and
  Arch recipe. `git diff --check` passed.
- `bash scripts/ci/check-release-assets.sh build/rc-0.1.0/assets --runtime-only`
  verified both 0.1.0 checksums, installed the old package, and exited 1 at
  the executable check. Screenshot's sole unresolved library was
  `libtomlplusplus.so.3`. Color Picker resolved all its libraries.
- `scripts/package-release.sh` generated the source archive and recipe from
  local commit `1ebe1dbea919c0a68f4329e83a76690811b38c70` using a separate
  Git index. Native Arch `makepkg --cleanbuild --force --noconfirm` built
  the candidate. The final change record carries the verification results
  added after that snapshot.
- The full verifier accepted both candidate checksums. The fresh Arch
  container pulled in `tomlplusplus` during `pacman -U` and resolved all
  shared libraries of both executables. The unprivileged launcher mapped
  on Sway 1.12, the CLI produced a decodable 800 × 600 PNG, and pacman
  removed both executables and desktop entries while preserving the sentinel.

- `bash scripts/ci/check-release-assets.sh build/arch-runtime-final/assets`
  exited 0. Both packaged desktop files validated and the installed CMake
  consumer passed all eight tests. The offline per-user source install,
  reinstall, failed-build recovery, modified-file preservation and collision
  checks all passed. Local logs are in `build/arch-runtime-final/`.

## 0.1.1 release candidate

The maintenance release uses CMake version 0.1.1 and Arch package release 1.
Qualification builds both downloads from the candidate commit and runs the
full artifact verifier again. The 0.1.0 negative control recorded above
covers the unchanged missing-dependency failure. Local qualification logs
are stored under `build/rc-0.1.1/`.
