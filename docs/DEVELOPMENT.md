# HoloNight Screenshot development

Before changing capture and editor chrome, preserving annotation and image colors, read the umbrella theme usage rules
([coordinated checkout](../../docs/design/theme-usage.md) · [standalone](https://github.com/lebedenko/holonight/blob/main/docs/design/theme-usage.md)).

## Build and run

Build on the host with CMake 3.25+, Ninja, Task, pkg-config, C and C++23 compilers, libwayland-client, `wayland-scanner`, the `wayland-protocols` XML files, LayerShellQt 6.6+, toml++, and Qt 6.11+ (Core, D-Bus, Gui, Widgets, Quick, Quick Controls, Wayland Client, and Test for the development preset). On Arch Linux, `qt6-base` provides Qt Wayland Client. Screenshot has no HoloNight package dependencies. Region selection also requires the compositor's `zwlr_layer_shell_v1` protocol.

```sh
task build
task test
task run
task run -- --help
task run PRESET=release -- --version
```

## Stage the HoloNight color picker backend

To try the HoloNight frozen preview, install this project into a staging prefix.
Configure the sibling `xdg-desktop-portal-holonight` with
`-DHOLONIGHT_PORTAL_SCREENSHOT=ON` and put the staging prefix first in its
`CMAKE_PREFIX_PATH` so it links the updated capture library. Build and install
the portal into the same prefix. Add the prefix's `bin` to `PATH` and its
`share` to `XDG_DATA_DIRS` in the staged session. Add this preference under
`[preferred]` in the staged session's active portal configuration, keeping
its other preferences, then start the portal broker in that session.

```ini
org.freedesktop.impl.portal.Screenshot=holonight
```

See [portal configuration lookup](https://flatpak.github.io/xdg-desktop-portal/docs/portals.conf.html)
for the active configuration file. Keep the session's Access backend
configured if the broker requires it to expose Screenshot. The HoloNight
backend returns the selected sRGB tuple to the caller. The standalone app writes the clipboard after it
receives a valid tuple.

## Code quality

Run `task check` with Docker for the pinned Arch acceptance gate. It runs the
quality-helper tests, formatting checks, REUSE, clang-tidy, QML lint, and CTest.
Run `task check:integration` to also stage the Release installation and build
and test against the installed capture package. GitHub Acceptance runs that
same integration gate.

For the optional native checks, install `clazy-standalone`, `cppcheck` with
its Qt library model, and `valgrind` alongside the native build tools. QML lint uses `qmllint`
from the Qt SDK selected by CMake. The sanitizer preset requires a compiler
and runtimes that support both ASan and UBSan. Valgrind on glibc needs debug
symbols that match the host's dynamic loader.

| Task | What it does |
| --- | --- |
| `task format` | Format owned C and C++ files in place with the pinned container tools. |
| `task format-check` | Check C and C++ formatting without editing files. |
| `task tidy` | Build and analyze owned translation units in the selected preset. |
| `task clazy` | Run the default Qt checks on owned translation units and treat warnings as errors. |
| `task asan-ubsan` | Build separately and run all 12 offscreen CTest entries with ASan and fatal UBSan. |
| `task test:tsan` | Build separately and run the full offscreen CTest suite with ThreadSanitizer. |
| `task valgrind` | Run the uninstrumented dev capture, editor, region, and PNG output tests offscreen. Memcheck errors and definite or indirect leaks fail the task. |
| `task cppcheck` | Analyze owned translation units with Qt modeling and warning, performance, and portability checks. Findings fail the task. |
| `task qml-lint` | Lint the launcher, editor, and region overlay. |
| `task license-check` | Validate REUSE metadata. |

`tidy`, `clazy`, `cppcheck`, and `qml-lint` default to `dev` and accept
`PRESET=release`. For example, run `task clazy PRESET=release`.
The static analyzers exclude generated Qt and Wayland translation units.
Clang-tidy runs up to four translation units concurrently by default, limited
by available CPUs. Set `TIDY_JOBS=2 task tidy` to change the native analysis
limit.
The session test requires
local Unix socket access in both test suites. Run the sanitizer suite in an
environment that lets LeakSanitizer inspect its processes.

`task test:tsan` requires Python 3, a C and C++ compiler with ThreadSanitizer
support, and its matching runtime on a host that permits the sanitizer’s
virtual address space layout and local Unix sockets for Wayland and D-Bus.
To select Clang on the first configure, run
`CC=clang CXX=clang++ task test:tsan`. To rerun a single test, use
`task test:tsan -- -R '^session$'`. The runner sets `TSAN_OPTIONS` to
collect per-process logs without suppressions and lets tests continue where
the runtime permits. It prints the logs after CTest exits, preserves a
nonzero CTest exit status, and exits with status 1 if CTest succeeds and
ThreadSanitizer produced a log.

## Check delayed region capture on Hyprland

The default asks the capture provider to exclude the pointer. On the tested Hyprland 0.57.2 session, the pointer appeared in both the tooltip capture and the equivalent direct grim capture without `-c`.

To try a delayed capture on Hyprland with Lua configuration, replace the executable and destination with absolute paths and choose a free key combination.

```sh
hyprctl eval 'hl.bind("SUPER + SHIFT + F10", hl.dsp.exec_cmd("/path/to/holonight-screenshot --region --delay-ms 3000 --output /tmp/holonight-region.png"))'
```

Press the shortcut and open a menu within three seconds, then repeat while hovering over a control until its tooltip appears. Check that the source application keeps focus until the overlay appears. Drag around the frozen menu or tooltip and press Enter. Inspect each PNG before taking the next capture. Remove the temporary binding after the check.

```sh
hyprctl eval 'hl.unbind("SUPER + SHIFT + F10")'
```

The controller contract, coordinate convention and subsequent milestones are described in the [capture design](capture.md). The [AI-DLC workflow](aidlc/README.md) explains how to spec, implement, and verify changes.

See the [user guide](USAGE.md) for capture options and configuration.

## Release packaging

Run `scripts/package-release.sh HEAD build/release-input` from a committed
candidate to generate the source archive and the Arch recipe. Run `makepkg`
as an unprivileged user in the generated recipe directory on Arch x86_64.

Source builds and downstream CMake consumers require Qt 6.11 or newer.
During packaging, `pkg-config` reports the build versions of `Qt6Core` and
`Qt6Qml`. Their major.minor versions set the binary minimums for `qt6-base`
and `qt6-declarative` respectively. A Qt 6.12.1 build requires both packages
at 6.12 or newer. The `qt6-svg` dependency stays unversioned.

After checksums pass, `scripts/ci/check-release-assets.sh` checks these
minimums against `.BUILDINFO` and the ELF version requirements of Screenshot
and Color Picker before installation. This offline check also runs with
`--runtime-only`.

GitHub-hosted Ubuntu runners build the package in a signature-verified Arch
x86_64 cloud image. The VM uses KVM when available and QEMU software emulation
otherwise. A separate runner verifies both downloads in clean Arch containers.
[Arch cloud images and signing key](https://github.com/archlinux/arch-boxes#releases)

To rehearse a release on a pushed PR branch, dispatch the workflow and watch
the resulting run.

```sh
gh workflow run release.yml --ref <branch>
gh run list --workflow release.yml --branch <branch>
gh run watch <run-id> --exit-status
gh run download <run-id> --name release-assets --dir build/rehearsal-assets
(cd build/rehearsal-assets && sha256sum -c SHA256SUMS)
```

Branch dispatches skip draft creation. A matching version tag whose commit is
reachable from `main` creates a draft after package verification. Look for
guest boot and SSH diagnostics in the `arch-vm-boot` artifact, the `makepkg`
output in **Build native Arch package**, and acceptance failures in
**Test both downloads in disposable Arch environments**.

To run the same VM packaging step locally, install QEMU x86_64, qemu-img,
xorriso, curl, GnuPG and the OpenSSH client. Generate the inputs first, then
run `scripts/ci/build-arch-release.sh build/release-input build/release-vm`
with a new output directory. Set `ARCH_VM_FORCE_TCG=1` to exercise software
emulation. The serial console is saved to `build/release-vm/arch-vm-boot.log`.
