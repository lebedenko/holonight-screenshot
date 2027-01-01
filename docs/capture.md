# Desktop acquisition

A delayed screenshot should preserve an open menu or a stationary tooltip. The application starts a single-shot precise timer after any visible capture controls have hidden. At expiry it asks its provider for the desktop with the requested cursor policy. Immediate capture uses a zero-duration timer and enters the same event-loop path.

## Capture countdown

The [CLI bypass](aidlc/2026-12-31-no-countdown.md) passes the original acquisition provider directly to the controller when `--no-countdown` is set or the delay is below 500 ms. This skips the surface and dismissal acknowledgement. The controller still applies the full delay and cursor policy. Window waits after the picker hides, Active Window resolves focus at expiry and Region checks the layout and freezes the desktop at expiry. The launcher uses the default countdown policy.

Delays of at least 500 ms can show a noninteractive layer-shell badge. The launcher or picker supplies its screen before hiding. Direct CLI lets the compositor place one badge. The app uses Qt's Wayland display when available and a separate event-driven connection under QCoreApplication. The [verified badge](aidlc/2026-12-26-countdown-implementation.md) has an inset accent outline with a blue fallback for GUI-free captures. The camera follows the Capture icon geometry. Fixed-width digit paths avoid a font database in headless mode.

The app schedules redraws from a monotonic deadline, rounding up to whole seconds. Missing protocols, a vanished target output before mapping or less than 100 ms left at initial configuration leave the delay invisible. A null attachment and commit start dismissal 16 ms before expiry. The role stays alive during acquisition. The controller's original timer starts the provider through a guard. If acknowledgement is absent or late, the guard blocks Screen and Area before any desktop read. Window and Active Window retain their isolated toplevel sources. A sync callback establishes request order only. Compositors can retain snapshots, so [pixel tests](aidlc/2026-11-24-countdown-osd.md) and physical qualification remain necessary.

## Operation lifetime

Each CaptureController represents one request and owns its timer. Its caller supplies a dedicated DesktopAcquisition that outlives the controller. Provider calls and result delivery take place on the controller thread. A provider may report a startup failure synchronously. The executable chooses its runtime application type after parsing the command line. Headless Screen and Active Window CLI requests use QCoreApplication. CLI Region uses QApplication and opens its selection surface after a validated frame is delivered.

Expiry moves the request from waiting to acquiring. Only an acquiring request can publish a frame or failure. Cancellation retires the request before stopping the timer or active provider, so a helper error during shutdown and a late frame both have no effect. Destroying an unfinished controller cancels the operation. A fresh capture uses a new operation.

## Live provider

The executable accepts `--target screen|area|window|active-window` and `--region` as an Area alias. A CLI capture copies the PNG and exits by default. `--output PATH` saves directly, and `--editor` opens the editor and retains an optional path until Save. Either option implies Screen when the target is omitted. Active Window is CLI-only. Screen and Active Window clipboard and direct-save captures use QCoreApplication. The executable accepts `--delay-ms N` (0 through `INT_MAX` milliseconds) and `--include-cursor`. Help and version work outside Wayland.

The Grim provider queries output layout at expiry using `hyprctl -j monitors` on Hyprland and read-only `wlr-randr --json` on Sway and labwc. On compositors without the Desktop snapshot source it runs `grim -s SCALE -t png -l 0 [-c] -` once at the highest active output scale, and queries the monitor layout again. Level 0 skips compression to shorten Screen acquisition and Region startup. The larger temporary PNG travels over a local pipe. In [M18](aidlc/2026-12-31-desktop-acquisition-profiling.md), the mixed-scale flat UI stream grew from 742 KB to 66.5 MB. Copy and Save use their own compression settings. Each layout query has a two-second deadline and grim has 15 seconds. The asynchronous children keep diagnostics separate from the PNG bytes. Cancellation kills the current child and discards the buffered PNG.

The two monitor snapshots must agree on active output identity, mode dimensions, logical positions, transforms and scales. The wlroots adapter also compares the current mode refresh rate and rejects overlapping outputs. Hyprland rejects active mirrors and powered-off outputs. The provider decodes the PNG in memory after validating the snapshots and publishes the frame only if its size matches the expected canvas.

## Launcher and editor controls

Custom launcher buttons, editor toolbar segments, rail tools and inspector choices share [InteractionSurface](../apps/screenshot/InteractionSurface.qml). Capture and enabled committed choices use solid Accent. Labels, icons, shape glyphs and stroke previews follow the fill through hover and press. Selected text must reach 4.5:1 in each state. Highlight and HighlightedText remain paired for text selection.

Keyboard focus draws a separate ring inside the control with a contrasting inner edge on selected fills. Pointer activation alone leaves it off. Disabled controls suppress feedback and retain their model selection. This includes the rail during a drawing gesture or pending crop. The inspector and property popovers scroll keyboard targets into view.

The optional HoloNight palette resolver supplies state colors and focus metrics. Standalone Qt uses the effective control palette and selects black or white by relative luminance when Accent lacks a matching foreground. Live scheme and accent updates repaint existing controls without rebuilding the editor or changing drafts, annotation colors or exported pixels.

### Editor color indicators

[EditorIndicatorPalette](../apps/screenshot/EditorIndicatorPalette.qml) pairs Accent with the matching theme foreground or a black or white edge chosen by relative luminance. Selection, pending crop, text bounds and 8 × 8 handles use logical pixels at every zoom. Adjacent translucent dark and light guides divide the image or pending crop into thirds. These layers belong to the viewport and never enter the document renderer or exports.

Keep preset, field, draft and recent colors unchanged under focus, hover and press. Draw feedback around samples. A separate Accent ring marks the committed preset, with a luminance-based checkmark on opaque colors and a slash for No fill. Disabled presets keep their value and lose active feedback. Black and white rings surround the opaque HSV center while the checkerboard preview shows draft opacity.

## Session capabilities and window capture

CaptureSession discovers globals from the actual Wayland display and checks the helpers on PATH. The Qt Quick launcher uses Qt’s display. Headless CLI requests open a Wayland connection with an event-driven registry listener. A dedicated Qt worker thread resolves the helper executables and probes grim help for `-T` with a two-second deadline for Active Window. Helper results are cached atomically in the private XDG runtime directory by boot, login session when available, connected Wayland socket, and helper search path. Cold launches use a bounded lock to share the probe. Registry discovery and the window subscription run on every connection. The session publishes once both helper and Wayland discovery finish. Session teardown stops the worker and reaps any running probe. Screen needs an output capture protocol and a layout backend. Area adds layer shell. Window needs the foreign toplevel list, foreign toplevel image source, image copy capture, and shared memory globals. The CLI and launcher use these same capability results.

The session keeps foreign toplevel handles alive, publishes title and app ID updates on their done events, and removes closed handles.

The launcher and CLI share the [window picker](USAGE.md#choose-a-window). Each opening focuses the empty search field with no selection. Each nonblank edit selects the first matching window without moving focus. Clearing the query or finding no matches clears selection. A proxy filters the incremental ID-ordered model by case-insensitive substring of title or application name, trimming the query. The source count distinguishes **No open windows** from **No matching windows**. Matching metadata updates preserve delegates and pointer input. Between edits, selection follows the compositor ID until the window closes or leaves the results. Compositor updates alone never choose a replacement. Confirmation checks both visibility and the live session.

Ctrl+F selects the query. Tab and Shift+Tab traverse search, list and actions. Up and Down from search move into the list. Arrows and unmodified list-only J/K commit a bounded selection, starting at the first result for Down or the last for Up. A separate focus ring marks the keyboard target. Enter confirms a selection or activates focused Cancel. Escape clears a nonempty query before canceling.

The [selected row](aidlc/2027-01-01-picker-contrast.md) uses an opaque window-colored base with 14% accent tint at rest, 20% on hover and 24% on press. The tint respects accent opacity. Both labels use window text when it reaches 4.5:1 against the fill, otherwise they use whichever of black or white gives higher contrast. Unselected rows use window text for the title and placeholder text for the subtitle. Palette changes update these colors in place.

After confirmation, the UI hides and waits for a Wayland sync on Qt’s display before starting the timer. The launcher uses the same hide barrier for Screen and Region. On Hyprland, it first uses `hyprctl` to disable animation for its own window so the compositor cannot include a closing snapshot in the desktop image. The selected capture delay starts after the hide sync. If Hyprland does not acknowledge the animation change, the launcher reports the failure before taking a screenshot. At expiry, the native Window provider resolves the selected ID to a live handle. It creates a foreign-toplevel image source and requests one frame with `ext-image-copy-capture-v1`. It asks the compositor to paint the cursor only when requested. The provider allocates a shared-memory buffer matching the advertised dimensions and a supported 24-bit or 32-bit RGB format. Packed 24-bit rows use a stride that is a multiple of 12 bytes. The provider removes row padding and applies the inverse buffer transform to return an upright, image-local frame. It releases the capture objects on completion, cancellation, window closure, compositor failure, or after a 15-second deadline.

### Desktop snapshots and focus

The [versioned source managers](../protocols/holonight-window-capture-v1.xml) share standard image-copy delivery and cancellation. On Desktop, Screen and Region request one upright scene snapshot between the same layout queries. The portal's default provider discovers the desktop manager without subscribing to windows. Desktop capture skips the intermediate PNG and moves the owned image into the frozen frame. An advertised source failure ends the request.

Window selects the isolated source with independent cursor and decoration bits. Both policies use the same ARGB path so client decorations and transparency survive. Without the manager the standard content source remains available. The launcher only applies the saved `includeDecorations` value to supported Window captures. Explicit `--include-decorations` requires Window or Active Window and compositor support.

At timer expiry, Desktop Active Window binds wlr foreign toplevel management and observes each handle through workspace membership v2. Two syncs collect handles and committed identifier batches. Exactly one live activated handle must map to one live ext identifier. Incomplete, ambiguous, missing or closed targets fail. No title matching or focus changes are involved.

For Active Window, the Grim provider resolves the identifier at expiry with Hyprland’s `activewindow` `stableId` or Sway’s focused tree node and `foreign_toplevel_identifier`, then runs `grim -t png -T ID [-c] -`. An empty window list or absent focus leaves session capabilities intact. Stock labwc has no focus lookup in this workflow.

The launcher disables target selection and Capture during discovery. Delay, cursor and editor controls are usable during discovery. The launcher remembers these settings and the target in `$XDG_STATE_HOME/holonight-screenshot/launcher.ini`, defaulting to `~/.local/state` when the variable is unset, empty, or relative. The four delay presets are None, 3 s, 5 s and 10 s. Legacy values outside the presets restore as None. Explicit CLI captures use their own flags. The launcher restores the saved target when supported and otherwise selects and saves the first available in Region, Screen, Window order. The Capture label and accessible name include the configured delay in seconds when nonzero. Capture takes focus and handles Return or keypad Enter once per press. With no supported targets, Capture stays disabled and the saved target is preserved. Unavailable targets show their reason in a tooltip and accessible description.

The launcher holds one capture at a time. A new failure opens a scrollable diagnostic popover once the launcher is visible and focus has settled. Escape dismisses it and returns focus to Capture for retry. Reopening details from the warning button beside Include mouse cursor returns focus to that button on dismissal. A separate Escape closes the launcher. Canceling the window picker returns to the launcher. Canceling region selection exits by default and can be configured to return to the launcher. The shared result handler opens the editor when requested, saves direct CLI output atomically, or copies the PNG. Launcher clipboard success submits a desktop notification and exits by default. Closing the editor returns to the launcher or exits for CLI captures.

Editor Copy and Save submit one [desktop notification](https://specifications.freedesktop.org/notification/latest/protocol.html) per completed action. Successful exports exit by default when the exported state is still current and no edit or modal dialog is active. Failure notifications include the output error and the editor stays open. Canceling the dialog preserves edits. The executable submits notifications asynchronously over Qt D-Bus and logs delivery errors as warnings.

## Frame coordinates

The provider supplies upright decoded pixels and their QColorSpace. An invalid color space represents unknown encoding. CaptureFrame takes a private copy of the pixels at acquisition, including when the provider wraps externally owned memory. Consumers receive read-only access to the image. An image-local frame uses top-left image coordinates.

A desktop frame also carries the logical output rectangles as displayed, their transforms and native scales, their actual raster rectangles, and the common capture scale. Raster coordinates start at the top-left pixel edge. Subtract the logical desktop bounding box origin and multiply both axes by the capture scale. The mosaic already incorporates output rotation and resampling. Hyprland applies the output transform to mode dimensions before dividing by scale and rounding the logical size. The wlroots output layout uses the integer part of the effective size. Grim truncates the scaled canvas dimensions and composites each output from its rounded-down start edges to its rounded-up end edges, clipped to the canvas. [Hyprland monitor sizing](https://github.com/hyprwm/Hyprland/blob/v0.57.2/src/output/Monitor.cpp) · [grim 1.5.0 renderer](https://sources.debian.org/src/grim/1.5.0%2Bds-1/render.c) For a desktop beginning at x = −1280 with capture scale 1.5, the seam at x = 0 is raster edge 1920.

## Frozen region selection

Launcher and CLI region selection show a frozen-screen hint on every output. A press hides it immediately. An empty selection restores it, while a valid selection keeps it hidden through moves and resizes. The hint lives in the preview only, outside the frozen frame used for export. Portal review, sharing and color picking omit it.

Region selection asynchronously checks for `zwlr_layer_shell_v1` on Qt's Wayland display before mapping any windows, including when the portal opens `RegionOverlay` directly. The overlay matches captured output names and logical geometry to Qt screens. It initializes every frozen Qt Quick preview before showing the group. Each view gets its own LayerShellQt overlay role, four anchors, and exclusive zone −1 to cover panels. The primary view gets exclusive keyboard focus and secondary views receive no keyboard input. The launcher and save dialog use ordinary Qt window roles.

Escape remains active while the group is opening. Selection starts only after every view is exposed at its captured logical size within the two-second configure deadline. Qt screen notifications and asynchronous layout polling detect topology changes, and confirmation runs a final layout check before returning a result. Protocol removal, output changes, unexpected closure, and QML or rendering failures hide the whole group before the terminal signal and defer destruction of the views.

After startup, an exposure or logical size mismatch starts a 500 ms recovery window for the overlay group. The frozen frame and selection remain active, including pointer movement and release. Further mismatches share the same deadline until all overlays recover. Confirmation waits for complete coverage, runs the final layout check, and checks coverage again before delivering a crop or sampled color. Expiry identifies the affected outputs and their coverage problems.

Run the capture with `QT_LOGGING_RULES='holonight.screenshot.overlay.debug=true'` and collect standard error to trace coverage loss, recovery, and expiry. Each entry reports the output name, exposure, actual and expected logical sizes, and whether a drag or confirmation is active.

A left-button drag follows the Wayland implicit pointer grab. Originating-surface coordinates are translated into desktop logical coordinates, so a single rectangle spans outputs. Each view paints its portion of the frozen mosaic with the area outside the selection dimmed. Release leaves the selection visible. Presses on the action buttons go to the controls, while a canvas drag retains its originating surface through release. Esc cancels the selection. CLI cancellation exits with status 2.

Launcher and explicit-output CLI Region use SelectionOnly mode. CLI Region without `--output` or `--editor` uses SelectionWithEditor with the same selection behavior. The lavender outline has eight resize handles. Drag a handle to resize while keeping the opposite edges fixed, drag inside to move the rectangle, or drag outside to replace it. Coordinates are clamped to the virtual desktop bounds, so the crop can span seams and gaps. The dimension badge follows the visible crop on the output with the most overlap, preferring the primary output on ties. Its dimensions use the same floor, ceil, and raster clipping rules as the exported PNG.

The action strip appears after a valid release on the same output as the badge. SelectionOnly offers Capture and Cancel. SelectionWithEditor offers Copy, Open in editor, and Cancel, and wraps on narrow outputs. The strip centers below that output’s visible crop when it fits, then above when there is room, or inside near the bottom when neither exterior position fits. Exterior placements leave 11 pixels of clearance for the 10-pixel resize hit radius. It can extend beyond small crops to keep the buttons on-screen. If the badge intersects the strip, it moves clear of the strip when space permits. The strip hides during drawing, movement, and resizing, while Esc stays available. The primary button and Enter (including keypad Enter) confirm the crop. In SelectionWithEditor, Shift+Enter and Open in editor request annotation for that capture. SelectionOnly ignores Shift+Enter. During the final layout check, confirmation buttons remain visible but disabled and Cancel stays available.

The app-local editor document stores the original capture, an ordered list of marks in source-image coordinates, and a committed pixel crop. The Qt Quick canvas maps pointer positions through zoom and crop origin. One compositor renders marks in order and clips to the crop, with blur sampling the pixels already rendered underneath. Text boxes have transparent backgrounds and wrap and clip within a four-pixel source-image inset. Editing and selecting a text box shows eight fixed-size handles. Resizing reflows text at its current font size. A draft keeps text and geometry outside the committed document until applied as one undo entry. Undo and redo store document states at completed edits. The canvas adds selection outlines, resize handles, and thirds guides as separate Qt Quick items. Installed region overlay modes retain their own capture-scale annotations and cross-output pointer grab.

| Shortcut | Editor action |
|---|---|
| `?` | Open Keyboard shortcuts |
| Ctrl+Wheel | Zoom at the pointer |
| Middle-button drag or Space + left drag on the focused canvas | Pan with any idle tool |
| `Ctrl++`, `Ctrl+-` | Step through the toolbar zoom levels |
| `Ctrl+0` | Restore Fit |
| `S`, `P`, `R`, `E` | Select, Pen, Rectangle, Ellipse |
| `A`, `Shift+L`, `T` | Arrow, Line, Text |
| `X`, `N`, `B`, `C` | Annotation Box, Number, Obscure, Crop |
| `Ctrl+U`, `Ctrl+R` | Undo, Redo, alongside the platform shortcuts |
| Arrow keys or `H`, `J`, `K`, `L` | Pan with Select active |

Open Keyboard shortcuts with the question-mark button immediately right of Show guides or by typing `?`, with Shift on layouts that require it. The scrollable dialog pauses editor shortcuts until Close or Escape restores focus to the previous control.

Canvas zoom uses the existing 12.5%–400% levels. From Fit, each direction selects the nearest strictly higher or lower level. Ctrl+Wheel uses 120 angle units per step or 40 logical pixels when vertical angle data is absent. Reversing direction, changing modifiers or ending the gesture clears partial steps. Shift+Wheel takes precedence and pans horizontally.

The canvas maps the pointer (or viewport center for controls and shortcuts) through scroll offsets, centered raster position, scale and crop origin. It clamps margins to the nearest source point and synchronously restores that point after scaling. Each axis scrolls only within its own bounds. Fitting axes remain centered at zero offset. Fit resets both axes.

Ctrl+Wheel and both pan gestures share the shortcut restrictions below. With the canvas focused, hold Space before pressing the left button to pan. Releasing Space during the drag keeps the pan active until you release the button. Panning uses viewport deltas even above handles and margins, blocks concurrent drawing and zoom, and ends on release or grab loss. Navigation changes only the view and remains available during asynchronous export without changing the submitted snapshot.

Tool, zoom, and help shortcuts are inactive during an edit or gesture, while an editable field has focus, or while an editor popup is open. Zoom in accepts both a dedicated Plus key and Plus typed with Shift.

Annotation Box pairs an auto-sized label with a curved leader in one mark. Click to place the label near the pinned tip, or drag from the tip to the preferred label center. The label wraps within the crop at up to 240 source pixels. Enter commits the callout, Shift+Enter inserts a line break, and Escape discards the draft. In Select, drag the label or the tip handle to adjust either end, or double-click the label to edit the text.

In Select, double-clicking inside a Text box or Annotation Box label opens the same inline draft as **Edit text** in the inspector. The cursor starts at the end. Ctrl+Enter applies either draft. Escape discards it. The inspector shows **Selected mark** throughout an existing edit, even while the canvas hides selection geometry. New drafts retain **Tool defaults**. Select without a mark shows a selection hint. Crop hides this context.

Each editor capture opens at Fit with Select active. Workflow loads valid per-tool values from `editor.ini` over the document's TOML and built-in defaults. A sidebar edit without a selection updates the document and writes the changed keys immediately. Failed writes log a warning, and the live document retains the edit. Sidebar edits to selected marks are recorded in undo history. The scrollable tool inspector groups the current tool or selected mark’s settings and shows its keyboard shortcut. Stroke presets and precise numeric fields use source pixels. Number offers illustrated Circle and Rounded square controls, with a badge-size slider that commits on release. Text and Annotation Box show their source-pixel font size, and Number derives its digit size from the badge diameter. See the [configuration documentation](../README.md) for the remembered settings.

Fill, Stroke, and Color fields show the current swatch and hex value, with **No fill** for transparent fills. Presets apply immediately. Open the color field to edit hex, RGB, HSV, HSL, or opacity, or use the portal eyedropper to sample a screen color. A cleared fill starts its draft from the stroke color. The color picker remembers the eight most recent distinct custom colors applied in the current editor session. Open the font summary to search font families and preview weight, italic, and size. Both pickers open beside their fields. **Apply** commits a changed draft in one undo step for a selection or saves it as a tool default. **Cancel**, Escape, and outside clicks discard the draft.

Editor hints appear after 500 ms of hover or visual keyboard focus. Numeric fields keep the px label separate from editable values and announce source pixels. The font preview uses the actual raster size. Overflow adds scrollbars and a Tab stop with arrow, Home and End navigation. Reopening resets both axes.

The shared property popover validates both button and keyboard application. Enter in a color value or font size field and Ctrl+Enter throughout either picker apply the draft, including keypad Enter. An open combo handles selection first. Search and family navigation retain plain Enter. Invalid drafts stay open. Apply and keyboard cancellation return focus to the opener.

Region selection maps the rectangle through `DesktopMapping::rasterEdge()` and clips the crop to the canvas. The editor rounds its pending crop outward to the nearest source pixels and clips it to the original image. The compositor transforms annotation colors from sRGB into the capture color space, with an sRGB display conversion for Qt Quick. Both editor exports render committed edits at full resolution and preserve the capture profile. Export is disabled during gestures, text drafts, and pending crops.

The editor renders the committed snapshot on the GUI thread. Workflow transfers the implicitly shared QImage, destination and history state ID to one single-use QThread. Only Copy and Save are disabled while it runs. A nonempty worker path selects **Saving…**, and an empty path selects **Copying…**. Each button reserves room for both translated labels and returns to its idle label when the worker clears. The worker encodes and writes the PNG or transfers it to wl-copy. The GUI thread handles path selection, notifications and exit. It joins the worker on queued completion before reading the result, and also waits during teardown without pumping events. Direct region and CLI output retain their synchronous path.

Success marks the submitted history ID clean. After emitting `exportingChanged`, Workflow reads the dirty state once for both feedback and automatic closing. A different committed history ID, including one on a new branch, produces **Screenshot copied** or **Screenshot saved** with a warning that changes made during copying or saving are excluded. Undoing back to the submitted ID restores the standard success title and empty body. Drafts, pending crops and view changes alone leave the ID unchanged.

Close requests during export coalesce into one normal close after success, waiting for modal editor dialogs before checking for discarded changes. Failure clears the request and leaves the previous clean state intact. Canceling path selection starts no job and sends no notification.

Each Save dialog checks the absolute `last_save_directory` in `editor.ini`, then `general.save_directory`, then `~/Pictures`, falling back to home. Unavailable folders are skipped without clearing state. Only successful interactive saves update the directory, before automatic exit. A state write failure logs a warning and leaves the export successful.

The shared PNG encoder streams saves to QSaveFile for atomic replacement. The dialog uses QFileDialog so the platform theme can use the FileChooser portal. Clipboard output sends PNG data to `wl-copy --type image/png`, whose background helper serves paste requests after application exit. CLI success exits 0, capture or clipboard failure exits 1, and picker or region cancellation exits 2.

## Acceptance and subsequent milestones

The tests deliver timer expiry directly and use a colored grid to check frame delivery, cursor forwarding, cancellation, failure and late events. A mixed-scale mosaic checks pixels on either side of the recorded output boundary. The same negative-origin, rotated mixed-scale fixture verifies the crop across raster edge 1920 and color metadata retention. Selection tests exercise redraw, release, cancellation, clips and gap-only rectangles. Annotation tests cover gesture commit and discard, Undo, redraw, confirmation gating, preview/export alignment at a mixed-scale seam, clipping and profile retention.

Fake helpers exercise the live provider stages, including a rotated mixed-scale layout, fractional canvas clipping, PNG decoding, child errors and deadlines, layout changes and cancellation. The [developer guide](DEVELOPMENT.md#check-delayed-region-capture-on-hyprland) gives a temporary Hyprland shortcut for checking that the delayed capture preserves an open menu and a stationary tooltip while the source application keeps focus.

When the portal becomes a second consumer, extract capture and selection into an installed package and test both consumers against it. The portal milestone owns authorization before acquisition and advertising the Screenshot interface once Screenshot and PickColor both work.

## Installed capture package

Install this project to expose `HolonightScreenshot::Capture` through
`find_package(HolonightScreenshot CONFIG REQUIRED)`. The target provides the
cancellable controller, compositor layout adapters and Grim acquisition, the frozen
desktop overlay, the annotation renderer, and PNG encoding. Consumers need
Qt 6.11+, libwayland-client, and LayerShellQt 6.6+. The installed CMake config resolves all targets needed by the static capture library.

The CLI handles arguments, clipboard transfer, and the save dialog. Its
installed-package build uses `-DSCREENSHOT_USE_INSTALLED_CAPTURE=ON` and a
`CMAKE_PREFIX_PATH` pointing to the provider installation.

The portal opens this overlay with a frozen frame and the requesting app’s
name. Area confirms with **Share** and uses the same crop and annotation
compositor as the CLI. Interactive requests start in Area and can switch to
Desktop. Desktop shows and shares the full captured frame. The point picker
maps a click into the capture-scale raster, checks the layout again, and
uses the image profile to convert the pixel to sRGB. Untagged pixels are
treated as sRGB. Escape and **Cancel** dismiss every review mode. Closing
the overlays releases their references to the captured pixels.
