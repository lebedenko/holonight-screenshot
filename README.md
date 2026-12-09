# HoloNight Screenshot

A Qt Quick screenshot launcher and CLI for Hyprland, Sway, and labwc. Run `holonight-screenshot` without arguments to open the launcher. Choose **Region**, **Window**, or **Screen**, then set a delay and optionally include the mouse cursor. Region captures the desktop first and opens a frozen selection overlay. Drag a rectangle across one or more outputs. Drag a handle to resize it or drag inside to move it. Watch the pixel dimensions, then press Enter to confirm or Esc to cancel. Window opens a live picker. Use the arrow keys to select a window and Enter to confirm. Screen captures the entire desktop across all outputs.

**Capture** copies the PNG to the clipboard, submits a desktop notification, and exits by default. Check **Open annotation editor** to open the capture in the editor instead. Manually closing an editor opened from the launcher returns to the launcher with the same settings. The launcher remembers the target, delay, cursor and editor settings. The delay presets are **None**, **3 s**, **5 s**, and **10 s**. The default is **None**, with cursor capture and the editor unchecked.

Build on the host with CMake 3.25+, Ninja, Task, pkg-config, C and C++23 compilers, libwayland-client, `wayland-scanner`, the `wayland-protocols` XML files, LayerShellQt 6.6+, toml++, and Qt 6.11+ (Core, D-Bus, Gui, Widgets, Quick, Quick Controls, Wayland Client, and Test for the development preset). On Arch Linux, `qt6-base` provides Qt Wayland Client. Screenshot has no HoloNight package dependencies. Region selection also requires the compositor's `zwlr_layer_shell_v1` protocol.

```sh
task build
task test
task run
task run -- --help
task run PRESET=release -- --version
```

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

## Configuration and state

The app reads `$XDG_CONFIG_HOME/holonight-screenshot/config.toml` at startup. An unset, empty or relative `XDG_CONFIG_HOME` uses `~/.config`. A missing file uses the defaults below. Invalid values produce a warning and use their defaults. A malformed TOML file produces a warning and uses all defaults.

| Section | Key | Default and behavior |
| --- | --- | --- |
| `[general]` | `save_directory` | `~/Pictures`. The starting folder for the Save dialog. Accepts absolute paths and expands a leading `~/`. An unavailable folder falls back to `~/Pictures`, then the home directory. An explicit `--output` takes precedence. |
| `[general]` | `close_on_region_cancel` | `true`. Canceling a launcher region capture exits the app. Set to `false` to return to the launcher. |
| `[general]` | `close_after_copy` | `true`. Successful editor Copy and launcher quick capture exit. Set to `false` to keep the editor open or return to the launcher. |
| `[general]` | `close_after_save` | `true`. Successful editor Save exits. Set to `false` to keep the editor open. |
| `[editor]` | `stroke_width` | `3` image pixels (1–256). Applies to Pen, Rectangle, Ellipse, Arrow, and Line. |
| `[editor]` | `text_font_family` | The application's default font family. |
| `[editor]` | `text_font_weight` | `400` (normal). Accepts Qt font weights 1–1000. |
| `[editor]` | `text_font_size` | `24` image pixels (1–256). |

For example, this configuration keeps the editor open after an export and sets a wider fallback stroke. Omitted keys use their built-in defaults.

```toml
[general]
close_after_copy = false
close_after_save = false

[editor]
stroke_width = 5
```

Each capture starts at **Fit** with **Select** active. When no annotation is selected, sidebar changes are saved immediately in `editor.ini` and restored on later captures and launches, including with `--editor`. Missing or invalid saved values fall back individually to TOML or built-in defaults. Editing a selected annotation changes only that annotation and can be undone.

The editor remembers these settings:

- Pen, Rectangle, Ellipse, Arrow, and Line each remember their stroke color and width.
- Rectangle and Ellipse also remember fill, including transparent fill. Rectangle remembers corner radius.
- Text and Annotation Box each remember color plus the font family, weight, italic, and size from **Font…**. Font sizes are in source pixels (1–256).
- Number remembers color, badge diameter, badge shape, and font family, weight, and italic. Its digits use half the badge diameter in source pixels, with a minimum of one pixel.
- Obscure remembers blur strength. Each capture starts in Blur mode.

Font settings are stored under the `tools/text`, `tools/annotationbox`, and `tools/number` groups in `editor.ini`. Each group accepts `family`, `weight` (1–1000), and `italic` (`true` or `false`). The `size` key stores the font size for Text and Annotation Box and the badge diameter for Number. Unavailable font families remain saved and are resolved by Qt at render time.

The tool settings sidebar starts expanded. Use the sidebar icon between **Save** and **Close** to change its visibility. The button is checked when the sidebar is visible and its tooltip reads **Hide tool settings** or **Show tool settings**. Hiding it gives the canvas more room while preserving the current tool, selection, and properties.

The editor restores sidebar visibility, normal size, and maximized state from `editor.ini`. Without a valid saved size, it requests 1600 × 900 logical pixels. The app fits the requested size to the available screen space where the 760 × 520 minimum allows. The compositor places the window. Both `editor.ini` and `launcher.ini` live under `$XDG_STATE_HOME/holonight-screenshot/` or `~/.local/state/holonight-screenshot/` when the variable is unset, empty or relative.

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
| `task asan-ubsan` | Build separately and run all nine offscreen CTest entries with ASan and fatal UBSan. |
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

## Command line

| Command | Result |
| --- | --- |
| `holonight-screenshot --target screen` | Capture the entire desktop and copy to the clipboard. |
| `holonight-screenshot --target area` | Use the same region selector as the launcher, then copy to the clipboard. `--region` is an alias. |
| `holonight-screenshot --target window` | Open the window picker, then copy to the clipboard. |
| `holonight-screenshot --output PATH` | Save a Screen capture directly. Combine with a target to save that target directly. |
| `holonight-screenshot --editor [--output PATH]` | Open the annotation editor. Defaults to Screen. With a path, Save writes to it when invoked. |
| `holonight-screenshot --target active-window --output PATH` | Save the window focused when the delay expires. Active Window is CLI-only and supports clipboard output, direct save, and the editor. |
| <a id="list-targets"></a>`holonight-screenshot --list-targets` | Print the session’s supported target names as a JSON array. |

Use `--delay-ms N` for a delay in milliseconds (0–2147483647) and `--include-cursor` to request the pointer. The delay starts after any launcher or window picker hides. Screen and Active Window clipboard and direct-save captures use no GUI. PNG output replaces the destination atomically. Direct CLI captures exit with status 0 on success, 1 on error, or 2 when the region selector or window picker is canceled. Help and version work outside a Wayland session.

## Wayland support

Screen and Region require `grim`, an output capture protocol, and the layout helper below. Region also requires layer-shell for the selection overlay. Window captures directly through the compositor’s foreign toplevel list, image source, image-copy, and shared-memory protocols. Active Window requires `grim -T`, the foreign toplevel list and image-copy protocols, and the focus helper below. Run [`holonight-screenshot --list-targets`](#list-targets) for the capabilities available in your current session.

| Compositor | Target prerequisites | Tested configurations and limitations |
| --- | --- | --- |
| Hyprland | `hyprctl` for layout and Active Window | Hyprland 0.57.2 nested at 1× and previously at 1×/2×. In the nested software-cursor test, the pointer appeared with both policies in the app and direct grim. |
| Sway | `wlr-randr --json` for layout and `swaymsg` for Active Window | Sway 1.12 headless at 1× verified large PNG clipboard persistence after exit. Earlier headless checks covered region capture at 1×/1.5×. |
| labwc | `wlr-randr --json` for layout. Window is available when its protocols are present. | Headless 1×/2× region selection was verified previously. Physical mixed-scale crop, mark alignment, cancellation, and layout recovery remain pending. Active Window is unavailable. |

See the [Wayland validation record](docs/aidlc/2026-12-09-wayland-capture-validation.md) for the test conditions and results.

## Review and annotate a capture

Use the left rail to select, move, or delete marks and to add pen strokes, rectangles, ellipses, arrows, text, number badges, and rectangular obscuring marks. The properties panel edits the selection or the active tool’s defaults. Undo and redo cover drawing, moves, deletes, property changes, and cropping. The canvas opens at **Fit** and offers **100%** and zoom steps. Scroll when the image extends past the viewport.

Choose **Obscure** (B) and drag a rectangle. **Blur** softens the covered area. **Redact** replaces the covered source pixels with opaque black, including where the area intersects a blur or another mark. Select an existing obscuring mark to change its mode. Tooltips show the keyboard shortcuts. The stroke and fill color dialog offers six presets alongside custom colors.

Hold Ctrl while dragging with **Rectangle** or **Ellipse** to draw a square or circle. Press or release Ctrl during the drag to update the preview. The shape you commit depends on whether Ctrl is held when you release the mouse button.

With **Text**, click for a two-line box or drag to set its size. Type on the canvas, then choose **Apply** or press Ctrl+Enter. Esc cancels the draft. To change existing text, select its box and choose **Edit text**.

In **Crop** mode, draw, move, or resize the crop and press Enter or **Apply** to commit. Press Esc or **Cancel** to discard the pending crop. **Show guides** toggles a thirds grid.

**Copy** (Ctrl+C) and **Save** (Ctrl+S) export the same full-resolution image with committed marks, crop, and capture color profile. Successful exports submit a desktop notification and close the app by default. A failed export reports the error and leaves the capture and annotations open. Copy uses `wl-copy` from the `wl-clipboard` package. **Save…** opens a PNG dialog when the CLI has supplied no destination. Canceling the Save dialog leaves the editor open with its edits intact. Canceling the dialog or capture preserves any existing destination.

Closing from the toolbar or window manager asks for confirmation when there are unexported changes or an edit in progress. **Keep editing** or Esc preserves the work and restores focus. **Discard changes** returns to the launcher for launcher captures and exits for CLI captures. Undoing or redoing back to the initial capture or most recently exported state allows immediate close, provided no edit is in progress.

The default asks the capture provider to exclude the pointer. On the tested Hyprland 0.57.2 session, the pointer appeared in both the tooltip capture and the equivalent direct grim capture without `-c`.

To try a delayed capture on Hyprland with Lua configuration, replace the executable and destination with absolute paths and choose a free key combination.

```sh
hyprctl eval 'hl.bind("SUPER + SHIFT + F10", hl.dsp.exec_cmd("/path/to/holonight-screenshot --region --delay-ms 3000 --output /tmp/holonight-region.png"))'
```

Press the shortcut and open a menu within three seconds, then repeat while hovering over a control until its tooltip appears. Check that the source application keeps focus until the overlay appears. Drag around the frozen menu or tooltip and press Enter. Inspect each PNG before taking the next capture. Remove the temporary binding after the check.

```sh
hyprctl eval 'hl.unbind("SUPER + SHIFT + F10")'
```

The controller contract, coordinate convention and subsequent milestones are described in the [capture design](docs/capture.md). The [AI-DLC workflow](docs/aidlc/README.md) explains how to spec, implement, and verify changes.

Licensed under GPL-3.0-or-later.
