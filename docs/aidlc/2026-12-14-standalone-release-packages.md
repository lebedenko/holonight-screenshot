# Standalone release packages

Status: Verified

Build a pacman package and a per-user source archive from the same Screenshot
revision. Keep the existing umbrella installation path. Qualify both downloads
on a clean system and record the build and runtime results before publishing.

## Construction

- [x] Add the standalone per-user installer with staged builds, desktop entries,
  ownership checks, and conservative removal.
- [x] Generate a source archive and checksum-verified Arch recipe from one Git
  revision. Keep non-LTO objects in the installed static capture archive so
  separate projects can link against it.
- [x] Add release artifact verification and draft-release automation. Document
  installations and the dedicated Arch runner.

## Local verification

- Native Arch `makepkg` generated one pacman package. Package checksums and the
  package inventory passed. The initial installed-consumer check exposed
  unusable LTO objects. The rebuilt archive exports the capture symbols.
- The extracted source archive installed as an unprivileged user into a data
  path with spaces. Both desktop entries validated, Screenshot reported 0.1.0,
  a failed build preserved the active installation, and removal preserved a
  modified desktop entry. A subsequent install refused to overwrite it.
- All 13 focused installer command and dependency-order checks passed. The
  broader umbrella suite ran 161 checks with two skips and one failure in
  Viewer's `test_explicit_choices_and_removal_preserved`.
- The rebuilt package installed and uninstalled with pacman in a disposable
  Arch environment. Both desktop entries validated and all eight tests in the
  separate installed-capture consumer passed. The same artifact check built,
  reinstalled, and removed the per-user source installation. The initial
  image's keyring update emitted a missing local signing key diagnostic, so
  the verifier now initializes the disposable pacman keyring first.
- The packaged executable discovered its targets and saved a valid
  800 × 600 PNG in an isolated headless Sway session.
- Pinned Screenshot integration acceptance passed all ten development tests,
  both staged desktop launcher validations, and all eight installed-consumer
  tests.
- ShellCheck 0.11.0 passed for the installer entry point, the release and
  verification scripts, and the Arch recipe. REUSE and diff checks passed.

## Screenshot 0.1.0 candidate qualification

`scripts/package-release.sh` archived temporary commit
`53681ec6eacc012c79dc8f65f044a51f3be50538` with tree
`8d5e3c0b8260a6639d9b1be12e5b633a2a3ccb6b`. Native Arch `makepkg -C` built
the package from that archive. Both artifacts passed `sha256sum -c SHA256SUMS`.

| Artifact | SHA-256 |
| --- | --- |
| `holonight-screenshot-0.1.0.tar.gz` | `b5c2cb7525220f305a0e63fe9200cb928237bd0b23d5acb8e35ae3c1908a7dd5` |
| `holonight-screenshot-0.1.0-1-x86_64.pkg.tar.zst` | `837be535ff8eea920c8ed52cc967852e1402986f12c01a71a54d672a10a84526` |

- **Arch package.** Installed the fresh package with `pacman -U` inside a
  disposable Arch container. Both desktop files validated. In labwc 0.20.3
  (wlroots 0.20.2), `gtk-launch org.holonight.Screenshot` opened a decorated
  Wayland toplevel. Escape closed the Region layer surface without writing a
  PNG. The installed `--region --editor` flow opened Save as a decorated
  toplevel with no preset output path. The PNG copied before and after
  cancelling Save matched byte for byte and contained the drawn line.
  Reopening Save exported the same 340 × 210 PNG.
- **Per-user source install.** Extracted the fresh archive and ran
  `./scripts/install.sh` as a disposable unprivileged Arch account.
  With `PATH=/usr/bin`, the installed Screenshot desktop entry launched the
  executable in the per-user data directory. It completed a 340 × 210 Region
  capture without an umbrella installation in the container.
- **Color Picker.** Both installed desktop entries picked the known solid
  color in isolated labwc and D-Bus sessions with xdg-desktop-portal 1.22.1
  and the host-native `xdg-desktop-portal-holonight` PickColor backend.
  Both left the exact text `#2458A4` on the clipboard after exit and preserved
  a seeded clipboard sentinel when cancelled with Escape. An older staged
  backend aborted with a stack-smashing diagnostic in the container. The
  host-native backend connected to the isolated session sockets and passed
  both checks.
- **Reused evidence.** The prior package inventory, install and uninstall,
  installed-consumer, and pinned integration results above cover unchanged
  build and runtime inputs. The separate Viewer defaults regression remains
  open in `test_explicit_choices_and_removal_preserved`.
- **Review scope.** The local commit differs from the tested snapshot only
  in this change record. Hosted release rehearsal and publication are
  outside this local qualification.
