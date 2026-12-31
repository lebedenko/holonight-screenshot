# HoloNight Screenshot user guide

See the [README](../README.md) for installation and a first capture.

## Choose a window

On HoloNight Desktop, select **Window** and enable **Include window decorations** for the compositor titlebar, buttons and borders. The checkbox starts off. The launcher remembers it independently and disables it when unavailable. Client-drawn frames remain part of the image either way. Fullscreen windows have no server frame. Shadows and invisible resize regions are excluded.

Select **Window** in the launcher or run `holonight-screenshot --target window`. Search has focus and no window is selected when the picker opens. Start typing part of a title or application name. Each edit selects the first match and leaves focus in search, so you can keep typing, press **Enter** to capture it, or use **Down** and **Up** to choose another match before pressing **Enter**. Search ignores case and surrounding spaces. Clearing the query clears the selection. Press **Ctrl+F** to return to search and select the query.

Click a row and choose **Capture**, or double-click to capture immediately. **Down** and **Up** move through the results from the list or search field. With no selection, Down starts at the first result and Up at the last. In the list, **J** and **K** also move down and up. In search they type normally.

Use **Tab** and **Shift+Tab** to move between search, the list and the buttons. **Enter** captures the selection unless **Cancel** has focus. **Esc** clears the search first. With an empty search, Esc returns to the launcher or exits the CLI with status 2. Reopening starts with an empty search.

## Review and annotate a capture

Use the left rail to select, move, or delete marks and to add pen strokes, rectangles, ellipses, arrows, text, number badges, and rectangular obscuring marks. The properties panel shows **Selected mark** when changes affect one annotation. **Tool defaults** changes are remembered for future marks. Undo and redo cover drawing, moves, deletes, property changes, and cropping.

The canvas opens at **Fit**. Use **Ctrl+Wheel** to zoom around the pointer. Over a margin, zoom follows the nearest image edge. The toolbar, percentage list and **Ctrl++** or **Ctrl+-** keep the center in view until you reach an edge. **Ctrl+0** fits and centers the whole image.

Drag with the middle mouse button or hold **Space** and drag with the left button on the focused canvas to pan with any tool, even over a selected mark or resize handle. Scroll normally or use **Shift+Wheel** to pan horizontally. Shift takes priority over Ctrl. In **Select**, you can also drag empty image space or use the arrow keys or **H/J/K/L**.

Finish drawing, moving, resizing, editing text or cropping before using Ctrl+Wheel, middle drag or Space+drag. Close any popup or dialog and leave editable settings fields first. You can navigate while a copy or save runs.

Choose **Obscure** (B) and drag a rectangle. **Blur** softens the covered area. **Redact** replaces the covered source pixels with opaque black, including where the area intersects a blur or another mark. Select an existing obscuring mark to change its mode. Tooltips show the keyboard shortcuts.

Color controls in the tool settings sidebar show six preset swatches. Fill also offers **No fill**. Click the current color to open the custom picker, which includes **Recent colors**.

In the color or font picker, press **Enter** in the hex, channel, opacity or font size field to apply the entire draft. **Ctrl+Enter** applies from anywhere in the picker. Keypad Enter also works. When a dropdown is open, Enter selects its highlighted option. Invalid values keep the picker open for correction. **Esc** discards the draft and returns focus to the opener.

Sizes marked **px** use source-image pixels regardless of zoom. If the font sample overflows, Tab to the preview and use the arrow keys to scroll 40 pixels at a time. **Home** and **End** jump to opposite corners. Tab continues to the picker buttons.

Hold Ctrl while dragging with **Rectangle** or **Ellipse** to draw a square or circle. Press or release Ctrl during the drag to update the preview. The shape you commit depends on whether Ctrl is held when you release the mouse button.

With **Text**, click for a two-line box or drag to set its size. Press Enter for a new line. With **Annotation Box**, drag from the tip to the label position. Enter applies the label. Shift+Enter inserts a line break in either tool.

To edit existing text, choose **Select** and double-click inside the text box or the Annotation Box label. You can also select the mark and choose **Edit text** in the properties panel. Press Ctrl+Enter to apply the draft or Esc to discard it.

In **Crop** mode, draw, move, or resize the crop and press Enter or **Apply** to commit. Press Esc or **Cancel** to discard the pending crop. **Show guides** toggles a thirds grid.

### Export and close

**Copy** (Ctrl+C) and **Save** (Ctrl+S) take a full-resolution snapshot when the export starts. It includes the committed marks, crop, and capture color profile. You can keep editing, undo, and redo while the PNG exports in the background. Those changes do not affect the snapshot. The active button reads **Copying…** or **Saving…** while the export runs. Both buttons and their shortcuts are disabled until it finishes.

Copy uses `wl-copy` from the `wl-clipboard` package. **Save…** opens a PNG dialog when the CLI has supplied no destination. **Save** writes directly to a supplied destination. Canceling the Save dialog leaves the editor open with its edits intact. Canceling the dialog or capture preserves any existing destination.

A successful export sends a desktop notification. If your committed edits differ from the exported snapshot when Copy or Save finishes, the notification tells you that the PNG leaves out changes made during export. Export again to include them. Undoing back to the exported state restores the usual success message. A gesture in progress, a text draft, a pending crop or a view change alone also gives the usual message.

The app closes automatically only if the corresponding preference is enabled, the exported snapshot is still current, and no edit or modal dialog is active. Both preferences are enabled by default.

Closing from the toolbar or window manager asks for confirmation when there are unexported changes or an edit in progress. Before the first successful export, the initial capture counts as clean. After that, undoing or redoing to the most recently copied or saved snapshot restores its clean status.

If you close during export, the editor waits for it to finish. On success, the usual discard confirmation applies to newer changes or an edit in progress. **Keep editing** or Esc preserves the work and restores focus. **Discard changes** returns to the launcher for launcher captures and exits for CLI captures. A failed export reports the error, cancels any pending close, and leaves the capture and edits open.

## Command line

| Command | Result |
| --- | --- |
| `holonight-screenshot --target screen` | Capture the entire desktop and copy to the clipboard. |
| `holonight-screenshot --target area` | Select an area, then press **Enter** to copy or **Shift+Enter** to annotate. `--region` is an alias. |
| `holonight-screenshot --target window` | Open the window picker, then copy to the clipboard. |
| `holonight-screenshot --output PATH` | Save a Screen capture directly. Combine with a target to save that target directly. |
| `holonight-screenshot --editor [--output PATH]` | Open the annotation editor. Defaults to Screen. With a path, Save writes to it when invoked. |
| `holonight-screenshot --target active-window --output PATH` | Save the window focused when the delay expires. Active Window is CLI-only and supports clipboard output, direct save, and the editor. |
| `holonight-screenshot --target active-window --include-decorations --include-cursor --output window.png` | Capture a framed window with the pointer if it is over the target. The decoration flag also works with `--target window`. Unsupported compositors reject the flag. |
| `holonight-screenshot --list-targets` | Print the session’s supported target names as a JSON array. |

Bind `holonight-screenshot --region` to one compositor shortcut. Drag out a region, then press **Enter** or click **Copy** to copy the crop and exit. Press **Shift+Enter** or click **Open in editor** to annotate it. The clipboard stays untouched until you choose **Copy** in the editor. Choose **Save** to export to a file. **Esc** cancels region selection.

The launcher and CLI region captures with `--output` or `--editor` offer **Capture** and **Cancel**. **Enter** confirms and **Shift+Enter** has no action. The launcher follows its **Open annotation editor** checkbox. With `--output PATH` alone, the CLI saves directly to that path. With `--editor --output PATH`, the CLI opens the editor and writes to that path when you choose **Save**.

Use `--delay-ms N` for a delay in milliseconds (0–2147483647) and `--include-cursor` to request the pointer. The delay starts after any launcher or window picker hides. For Region, the desktop freezes when the delay expires. Screen and Active Window clipboard and direct-save captures open no application window. Even these commands can show a countdown badge for delays of at least 500 ms on supported compositors. The badge clears before capture.

Use `--no-countdown` to hide the badge for any CLI target, including with `--editor`. The full delay still applies. For example, `holonight-screenshot --target screen --delay-ms 3000 --no-countdown --output screenshot.png` waits three seconds before capture. The flag also works below 500 ms, when the badge is already hidden. On its own, it copies an immediate Screen capture to the clipboard. Repeating it has the same effect. It cannot be combined with `--list-targets`.

PNG output replaces the destination atomically. Direct CLI captures exit with status 0 on success, 1 on error, or 2 when the region selector or window picker is canceled. Help and version work outside a Wayland session.

## Wayland support

Screen and Region use the layout helper below and either the HoloNight Desktop snapshot protocol or `grim` with output capture. Region also requires layer-shell for the selection overlay. Window captures directly through the compositor’s foreign toplevel list, image source, image-copy, and shared-memory protocols. On Hyprland and Sway, Active Window requires `grim -T`, the foreign toplevel list and image-copy protocols, and the focus helper below. Run [`holonight-screenshot --list-targets`](#command-line) for the capabilities available in your current session.

| Compositor | Target prerequisites | Tested configurations and limitations |
| --- | --- | --- |
| HoloNight Desktop | `wlr-randr --json` for layout. Native focus and capture protocols for Active Window. | Optional server frames and independent cursor settings on M13b. |
| Hyprland | `hyprctl` for layout and Active Window | Hyprland 0.57.2 nested at 1× and previously at 1×/2×. In the nested software-cursor test, the pointer appeared with both policies in the app and direct grim. |
| Sway | `wlr-randr --json` for layout and `swaymsg` for Active Window | Sway 1.12 headless at 1× verified large PNG clipboard persistence after exit. Earlier headless checks covered region capture at 1×/1.5×. |
| labwc | `wlr-randr --json` for layout. Window is available when its protocols are present. | Headless 1×/2× region selection and physical 1.25×/1.5× crop, mark alignment, cancellation, and cable disconnect and reconnect recovery were verified. Active Window is unavailable. |

See the [Wayland validation record](aidlc/2026-12-09-wayland-capture-validation.md) for the test conditions and results.

On Sway 1.12 and stock labwc 0.20.3 with wlroots 0.20.3, a software cursor can persist in Screen and Region after an inclusive capture. Native window sources can omit the requested cursor. Check the captured image before sharing.

## Configuration and state

The app reads `$XDG_CONFIG_HOME/holonight-screenshot/config.toml` at startup. An unset, empty or relative `XDG_CONFIG_HOME` uses `~/.config`. A missing file uses the defaults below. Invalid values produce a warning and use their defaults. A malformed TOML file produces a warning and uses all defaults.

| Section | Key | Default and behavior |
| --- | --- | --- |
| `[general]` | `save_directory` | `~/Pictures`. The starting folder for the first Save and the fallback when the last save folder is unavailable. Accepts absolute paths and expands a leading `~/`. An unavailable folder falls back to `~/Pictures`, then the home directory. An explicit `--output` takes precedence. |
| `[general]` | `close_on_region_cancel` | `true`. Canceling a launcher region capture exits the app. Set to `false` to return to the launcher. |
| `[general]` | `close_after_copy` | `true`. After a successful editor Copy, exit if the [automatic close conditions](#export-and-close) are met. Successful launcher quick captures exit. Set to `false` to keep the editor open or return to the launcher. Direct CLI copies exit after completion. |
| `[general]` | `close_after_save` | `true`. After a successful editor Save, exit if the [automatic close conditions](#export-and-close) are met. Set to `false` to keep the editor open. |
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

After a successful Save through the dialog, the editor remembers the folder in `editor.ini` as `last_save_directory` across captures and restarts. Canceling, failed saves, copying and explicit `--output` paths leave it unchanged.

The editor restores sidebar visibility, normal size, and maximized state from `editor.ini`. Without a valid saved size, it requests 1600 × 900 logical pixels. The app fits the requested size to the available screen space where the 760 × 520 minimum allows. The compositor places the window. Both `editor.ini` and `launcher.ini` live under `$XDG_STATE_HOME/holonight-screenshot/` or `~/.local/state/holonight-screenshot/` when the variable is unset, empty or relative.
