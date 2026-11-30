# Standalone HoloNight Color Picker

Status: Verified

## Inception

Add a desktop and terminal entry point for portal PickColor and a live pixel preview on the existing frozen HoloNight overlay.

- [x] A valid portal response copies uppercase HEX without a newline and exits successfully.
- [x] Cancellation preserves the clipboard, and failures report diagnostics.
- [x] The 11×11 preview follows the active output, and its center matches the confirmed sRGB pixel.
- [x] The existing portal contract and shipped routing are preserved.

## Construction

- [x] Add the [standalone client and desktop entry](../../apps/color-picker/).
- [x] Add [frozen-frame sampling](../../src/capture/capture_frame.cpp) and the [preview card](../../src/capture/RegionPreview.qml).
- [x] Document [staged routing and launch](../../README.md#pick-a-screen-color).

## Verification and handoff

- The focused `capture`, `region`, and `region-preview` CTest entries passed.
  The capture grid exercises the fractional-scale seam, blank edge pixels,
  and sRGB conversion. The QML test checks card text and edge placement and
  confirms that the Cancel control stays in place as the pointer moves.
- `task qml-lint`, `task format-check`, and `desktop-file-validate` passed.
  `task test` passed all nine entries with local Unix socket access for the
  Wayland session test.
- A private D-Bus session with a fake `wl-copy` verified the exact seven
  clipboard bytes, normal and early responses, alternate request paths,
  duplicate responses, cancellation, invalid tuples, portal errors, broker
  disappearance, initial-call timeout, and clipboard-helper failure. The
  error dialogs were dismissed to verify exit status 1, and the helper was
  invoked only after successful validation.
- Rebuilt and installed the sibling portal with `HOLONIGHT_PORTAL_SCREENSHOT=ON`
  against the installed capture library in `build/color-picker-stage/prefix`.
  Its focused `portal-screenshot-tests`
  passed with a private D-Bus socket.
- In nested Hyprland, routed Screenshot to the staged HoloNight backend and
  kept GTK Access for the stock broker. A terminal launch displayed the
  known `#2458A4` swatch and copied those exact bytes after exit. Launch via
  the Hyprlauncher desktop application menu also copied the expected value. Escape and the
  stationary Cancel button exited with status 2 and preserved the clipboard.
  An external public PickColor call returned only the expected RGB tuple
  and preserved the clipboard.

## Build-tree launch follow-up

Status: Verified

A direct build-tree launch should reach PickColor without a host-portal
registration warning when the desktop entry is absent. Installed launches
should keep the desktop identity. Match the Screenshot launcher’s desktop
entry lookup.

The rebuilt development binary picked and copied `#2458A4` without a
host-portal registration warning in nested Hyprland with the desktop
entry absent from its XDG application search paths. The staged
Hyprlauncher menu launch still registered `org.holonight.ColorPicker`
and copied the same value.

All nine `task test` entries passed after the fix.

## Clazy follow-up

Replace the global Qt strings, normalize the D-Bus slot signature, and
send the empty parent identifier without an empty string literal.
Acceptance is a clean Clazy run with the same PickColor behavior.

The color card test now uses numeric RGB channels for its fixture.
`task clazy` passed all 22 translation units. The focused QML test
and the private D-Bus and clipboard checks passed after the changes.

The full `task check` passed, including the extended checks.
