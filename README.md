# HoloNight Screenshot

HoloNight Screenshot captures and annotates screenshots on Wayland and provides a command-line interface for shortcuts and scripts.

![Launcher with Region selected, no delay and both checkboxes off](docs/screenshots/launcher.png)

*Choose Region, Window or Screen, then set a delay, include the cursor or open the editor after capture.*

## Install

### Arch Linux (x86_64)

Download the `holonight-screenshot-<version>-1-x86_64.pkg.tar.zst` package and
`SHA256SUMS` from the [latest release](https://github.com/lebedenko/holonight-screenshot/releases/latest).
From the download directory, check the package checksum and install it.
Replace `<version>` with the version from the downloaded filename.

```sh
pkg='holonight-screenshot-<version>-1-x86_64.pkg.tar.zst'
awk -v pkg="$pkg" '$2 == pkg' SHA256SUMS | sha256sum --check &&
    sudo pacman -U "./$pkg"
```

### Build from source

The standalone installer builds Screenshot and Color Picker from source. It
requires Python 3.11+, CMake 3.25+, Ninja, pkg-config, C and C++23 compilers,
Qt 6.11+, LayerShellQt 6.6+, toml++, libwayland-client, `wayland-scanner`, and
the `wayland-protocols` XML files. See the [developer guide](docs/DEVELOPMENT.md#build-and-run)
for the Qt modules and package notes.

Download the `holonight-screenshot-<version>.tar.gz` archive and `SHA256SUMS` from the
[latest release](https://github.com/lebedenko/holonight-screenshot/releases/latest).
In the download directory, replace `<version>` with the downloaded version. Verify the archive and run the installer without `sudo`.

```sh
archive='holonight-screenshot-<version>.tar.gz'
awk -v file="$archive" '$2 == file' SHA256SUMS | sha256sum --check &&
    tar -xzf "$archive" &&
    cd "${archive%.tar.gz}" &&
    ./scripts/install.sh
```

Launch the apps from the desktop menu or add `~/.local/bin` to your shell's `PATH`
to run them from the command line. Clipboard workflows require `wl-copy` from
`wl-clipboard`.

### Wayland support

The launcher supports Hyprland, Sway, and labwc. Available targets depend on the compositor and installed helpers. Screen and Region need `grim` and either `hyprctl` on Hyprland or `wlr-randr` on Sway and labwc. Region also needs layer-shell. See the [support matrix](docs/USAGE.md#wayland-support) for Window and Active Window requirements and tested configurations.

## Take a screenshot

Open **HoloNight Screenshot** from the desktop menu or run `holonight-screenshot` without arguments. Choose a target, set a delay or include the cursor if needed, then select **Capture**.

- **Region** freezes the desktop. Each display shows a hint until you start dragging. Drag to select an area across one or more displays, then move or resize it as needed. Press **Enter** or click **Capture** to confirm using the launcher's **Open annotation editor** setting. Press **Esc** to cancel.
- **Window** opens a live picker. Type part of a title or application name to select the first match. Use **Up** and **Down** to change the selection, then press **Enter**.
- **Screen** captures the entire desktop across all displays.

By default, Capture copies a PNG to the clipboard, submits a notification, and exits. On HoloNight Desktop, **Include window decorations** adds the server frame to Window captures. It defaults off. The launcher remembers it separately from your target, delay, cursor, and editor settings. Delay presets are **None**, **3 s**, **5 s**, and **10 s**. On first launch, the delay is **None** and cursor capture and the editor are unchecked.

The Capture button shows the selected delay, for example **Capture (3 s)**. On supported compositors, a countdown badge shows the remaining seconds and disappears before capture.

Press **Esc** to close the launcher. If capture fails, details open automatically. Press **Esc** to dismiss them, then **Enter** to retry or **Esc** again to close. The warning button reopens the details.

### Review and annotate a capture

Check **Open annotation editor** before capturing to crop, mark up, blur, or redact the image. Double-click a text box or an Annotation Box label to edit it. Select a mark to change its properties in the sidebar.

Use **Ctrl+Wheel** to zoom at the pointer. Pan with the middle mouse button or hold **Space** and drag with the left button on the focused canvas. Press **Ctrl+0** to fit the image.

**Copy** and **Save** export a snapshot in the background. You can keep editing while the PNG is encoded. Export again to include later changes.

Closing the editor manually returns to the launcher with the same settings. See the [editor guide](docs/USAGE.md#review-and-annotate-a-capture) for controls and shortcuts.

![An arrow and a selected ellipse highlight Saturday’s 32 km on a weekly distance chart. The inspector shows fill, stroke and width.](docs/screenshots/annotation-editor.png)

*The inspector shows Selected mark when changes apply to the highlighted ellipse.*

## Command line

```sh
holonight-screenshot --target screen
holonight-screenshot --target active-window --include-decorations --output window.png
holonight-screenshot --region
holonight-screenshot --target area --delay-ms 3000 --output capture.png
holonight-screenshot --editor
```

With `--region` alone, press **Enter** to copy the selection or **Shift+Enter** to open it in the annotation editor. In the delayed example, the desktop freezes after three seconds. Select a region and press **Enter** to save directly to `capture.png`.

![A frozen chart selected with resize handles above Copy, Open in editor and Cancel](docs/screenshots/region-overlay.png)

*With `--region` alone, choose whether to copy or annotate after selecting the area.*

<a id="list-targets"></a>
Run `holonight-screenshot --list-targets` to see the targets available in your session. See the [CLI reference](docs/USAGE.md#command-line) for all options and exit codes.

## Pick a screen color

Launch **HoloNight Color Picker** from the desktop menu or run
`holonight-color-picker`. Hover over a pixel to inspect it, then click to copy
its uppercase `#RRGGBB` value as plain text without a trailing newline and exit. Escape or **Cancel**
preserves the previous clipboard. The app requires `wl-copy` from
`wl-clipboard` and an XDG Desktop Portal backend that implements
[PickColor](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html#org-freedesktop-portal-screenshot-pickcolor).
The session's chosen backend provides the picker UI. Exit status is 0 after a
successful copy, 2 on cancellation, and 1 on failure with an error dialog and
a diagnostic on stderr.

The HoloNight preview shows both hex and integer RGB, for example `#58A4FF`
and `RGB 88, 164, 255`. After copying, the standalone picker requests a
low-urgency notification such as **Copied #58A4FF to clipboard.** Your desktop
decides whether to honor the requested 1.5-second duration, silence and
exclusion from history. A notification failure leaves the copy successful.

If the notification covers your next target, wait for it to disappear before
reopening the picker. A frozen preview can retain the notification even after
it disappears from the desktop.

See the [developer guide](docs/DEVELOPMENT.md#stage-the-holonight-color-picker-backend) to try the HoloNight portal's frozen preview in a staging session.

## Configuration and state

The app reads `$XDG_CONFIG_HOME/holonight-screenshot/config.toml`, or `~/.config/holonight-screenshot/config.toml` by default. See the [configuration reference](docs/USAGE.md#configuration-and-state) for defaults, an example, and the settings remembered between captures.

## Uninstall

For the Arch package, run `sudo pacman -R holonight-screenshot`.

For a per-user source install, run the following from the extracted source directory.

```sh
./scripts/install.sh --uninstall
```

## Code quality

See the [developer guide](docs/DEVELOPMENT.md#code-quality) for native checks and container acceptance.

Licensed under [GPL-3.0-or-later](LICENSE).
