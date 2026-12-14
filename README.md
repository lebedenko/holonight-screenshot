# HoloNight Screenshot

HoloNight Screenshot captures and annotates screenshots on Wayland and provides a command-line interface for shortcuts and scripts.

![Decorated HoloNight Screenshot launcher showing Region, Window, and Screen capture options](docs/screenshots/launcher.png)

*HoloNight Screenshot launcher with Region selected*

## Install
For standalone downloads, see the [0.1.0 installation instructions](docs/releases/v0.1.0.md).
The umbrella source workflow below is available for development.

From the root of the [HoloNight umbrella checkout](https://github.com/lebedenko/holonight#installing-from-source), run:

```sh
task install -- holonight-screenshot
```

The umbrella builds the component from source on the host. For build dependencies and running from a component checkout, see the [developer guide](docs/DEVELOPMENT.md#build-and-run).

### Wayland support

The launcher supports Hyprland, Sway, and labwc. Available targets depend on the compositor and installed helpers. Screen and Region need `grim` and either `hyprctl` on Hyprland or `wlr-randr` on Sway and labwc. Region also needs layer-shell. See the [support matrix](docs/USAGE.md#wayland-support) for Window and Active Window requirements and tested configurations.

## Take a screenshot

Open **HoloNight Screenshot** from the desktop menu or run `holonight-screenshot` without arguments. Choose a target, set a delay or include the cursor if needed, then select **Capture**.

- **Region** freezes the desktop. Drag to select an area across one or more displays, then move or resize it as needed. Press **Enter** or click **Capture** to confirm using the launcher's **Open annotation editor** setting. Press **Esc** to cancel.
- **Window** opens a live picker. Use the arrow keys and Enter to select a window.
- **Screen** captures the entire desktop across all displays.

By default, Capture copies a PNG to the clipboard, submits a notification, and exits. The launcher remembers your target, delay, cursor, and editor settings. Delay presets are **None**, **3 s**, **5 s**, and **10 s**. On first launch, the delay is **None** and cursor capture and the editor are unchecked.

### Review and annotate a capture

Check **Open annotation editor** before capturing to crop, mark up, blur, or redact the image. Choose **Copy** or **Save** to export the result. Closing the editor manually returns to the launcher with the same settings. See the [editor guide](docs/USAGE.md#review-and-annotate-a-capture) for controls and shortcuts.

![Decorated HoloNight Screenshot annotation editor showing a Ghostty terminal on the desktop with the Ellipse tool selected](docs/screenshots/annotation-editor.png)

## Command line

```sh
holonight-screenshot --target screen
holonight-screenshot --region
holonight-screenshot --target area --delay-ms 3000 --output capture.png
holonight-screenshot --editor
```

With `--region` alone, press **Enter** to copy the selection or **Shift+Enter** to open it in the annotation editor. In the delayed example, **Enter** saves directly to `capture.png`.

<a id="list-targets"></a>
Run `holonight-screenshot --list-targets` to see the targets available in your session. See the [CLI reference](docs/USAGE.md#command-line) for all options and exit codes.

## Pick a screen color

Launch **HoloNight Color Picker** from the desktop menu or run
`holonight-color-picker`. Hover over a pixel to inspect it, then click to copy
its uppercase `#RRGGBB` value as plain text and exit. Escape or **Cancel**
preserves the previous clipboard. The app requires `wl-copy` from
`wl-clipboard` and an XDG Desktop Portal backend that implements
[PickColor](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html#org-freedesktop-portal-screenshot-pickcolor).
The session's chosen backend provides the picker UI. Exit status is 0 after a
successful copy, 2 on cancellation, and 1 on failure with an error dialog and
a diagnostic on stderr.

See the [developer guide](docs/DEVELOPMENT.md#stage-the-holonight-color-picker-backend) to try the HoloNight portal's frozen preview in a staging session.

## Configuration and state

The app reads `$XDG_CONFIG_HOME/holonight-screenshot/config.toml`, or `~/.config/holonight-screenshot/config.toml` by default. See the [configuration reference](docs/USAGE.md#configuration-and-state) for defaults, an example, and the settings remembered between captures.

## Uninstall

From the HoloNight umbrella root, run:

```sh
task uninstall -- holonight-screenshot
```

If an installed HoloNight portal depends on Screenshot, the umbrella requires you to select that dependent for removal too. See the [umbrella installation guide](https://github.com/lebedenko/holonight#installing-from-source) for scoped removal.

## Code quality

See the [developer guide](docs/DEVELOPMENT.md#code-quality) for native checks and container acceptance.

Licensed under [GPL-3.0-or-later](LICENSE).
