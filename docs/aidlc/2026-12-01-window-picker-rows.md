# Window picker rows

Status: Verified

## Inception

Improve the presentation of the existing [window picker](../capture.md) and
resolve its app icons through Qt using desktop-entry metadata.

### Acceptance criteria

- Rows align with a 24 px icon slot, 10 px horizontal padding, 46 px minimum
  height, and 4 px spacing. Long text elides and duplicate subtitles disappear.
- The full title and distinct app name are accessible, and a truncated title
  appears on hover. Hover and selection have rounded feedback.
- Named and absolute-path icons render in full color. Missing icons leave the
  slot empty. App ID changes update the existing row.
- Dialog dimensions, row ordering, selection by ID, and input behavior are
  preserved, including title changes during a click.

- The dialog has a fixed medium-weight heading, a scrolling list bounded by
  subtle dividers, and a fixed full-width tinted footer with right-aligned buttons.

## Construction

- [x] Extend desktop-entry metadata and connect a Qt Quick image provider in
  [the workflow](../../apps/screenshot/workflow.cpp) and
  [picker model](../../apps/screenshot/workflow.h).
- [x] Update [picker row styling](../../apps/screenshot/WindowPicker.qml) and
  cover icons and live updates in the [session suite](../../tests/session_test.cpp).
  Update the [launcher suite](../../tests/launcher_test.cpp) fixture for the new role.

- [x] Add a fixed heading, list dividers, and a tinted action bar in
  [the picker layout](../../apps/screenshot/WindowPicker.qml).

## Verification and handoff

- The focused launcher and session suites passed. The icon regression verifies
  a named test theme icon, an absolute path containing spaces and URL-sensitive
  characters, and a transparent result for an unresolved icon. It verifies
  that app ID changes preserve the delegate and selected ID. Existing session
  coverage passed for title changes during a click and after selection.
- `task qml-lint`, `task format-check`, and `git diff --check` passed.
  The final `task test` run passed all nine suites. The session tests required
  execution outside the sandbox to create their local sockets.
- On Hyprland with the Holonight Qt theme, checked native 1.25× and effective
  1× using `QT_SCALE_FACTOR=0.8` on the 1.25× output. Cropped picker captures
  showed aligned empty icon slots, full-color icons, title elision and the
  full title tooltip, duplicate subtitle suppression, hover feedback, and
  keyboard selection. The picker retained its 460×380 logical size.
- Qt 6.12.1 with `QT_QPA_PLATFORMTHEME=holonight` still leaves Keymapp's icon
  slot empty. The separate probe in `/tmp/holonight-qt-pixmaps-bug.md` confirmed
  discovery after adding `/usr/share/pixmaps` to Qt's fallback paths.
  The platform-theme fix belongs in holonight-qt.

### Header and footer follow-up

- The focused launcher suite and `task qml-lint` passed.
- Hyprland checks at native 1.25× and effective 1× showed the heading aligned
  with the rows, both dividers visible, and the tinted footer fixed while the
  list scrolled. The buttons stayed right-aligned with Capture disabled before
  selection and enabled after a Down keypress.
- The full `task test` run passed all nine suites. `git diff --check` passed.
