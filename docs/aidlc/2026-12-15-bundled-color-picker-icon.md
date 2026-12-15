# Bundle the Color Picker icon and simplify installation instructions

Status: Verified

## Inception

Bundle the existing HoloNight Color Picker artwork with Screenshot so the
desktop entry resolves through the standard hicolor fallback theme. Document
the Arch Linux package and standalone per-user source workflows in the README.
Show the actual frozen region overlay on a sample desktop.

### Acceptance criteria

- [x] The staged desktop entry validates and its icon resolves to the bundled SVG.
- [x] The standalone installer installs and tracks both icons, upgrades a
  Screenshot-only icon manifest, and removes unchanged icons on uninstall.
- [x] The installer rejects unmanaged and modified icons on install and
  preserves modified icons on uninstall.
- [x] The README links resolve and its commands match the installer.

- [x] The Arch package installs and removes the Color Picker icon.
- [x] The README shows both region actions and documents package verification.

## Construction

- [x] Copy the icon and install it with the Color Picker desktop entry.
- [x] Extend the per-user installer's existing manifest and collision checks.
- [x] Document the Arch package and standalone source installer in the README.
- [x] Capture the live region overlay for the README.

## Verification and handoff

- `bash scripts/ci/integration.sh` validated the staged desktop entries and
  matched the installed hicolor SVG byte for byte with the bundled artwork.
- In a disposable home and data directory, the standalone installer passed a
  clean install, an upgrade from a manifest that tracked only the Screenshot
  icon, and removal of unchanged icons. Install rejected unmanaged and locally
  modified Color Picker icons and uninstall preserved the modified icon.
- GitHub release metadata confirmed v0.1.1 and its package, `SHA256SUMS`, and
  source tarball filenames. The 1024 × 640 README image was captured with
  `grim` from the actual overlay on a disposable headless Sway desktop. Both
  actions appear below the frozen selection. The sample desktop used Ghostty
  and the HoloNight Wallpapers Violet Nebula Waves artwork.
- `task test` passed 11/11 and the installed-consumer suite passed 9/9.
- `makepkg --noconfirm` built the x86_64 candidate, and `pacman -Qlp` listed
  the Color Picker icon. The disposable Arch runtime check passed and verified
  that Pacman installed and removed the icon.
- README local links, anchors, and image paths resolved. The documented checksum
  command passed for the candidate Arch asset. `git diff --check` passed.
