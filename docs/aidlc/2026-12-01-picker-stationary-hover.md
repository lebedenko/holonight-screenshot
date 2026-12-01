# Suppress stationary-pointer hover when the window picker opens

Status: Verified

## Inception

Qt Quick can hover a control on pointer entry when the picker opens beneath a stationary pointer. Gate hover for rows, title tooltips, footer buttons, and the scrollbar in the shared launcher and CLI picker. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Entry, same-position movement, and release leave hover suppressed. Movement to a different position enables hover without selecting a row or enabling Capture.
- [x] Reopening resets hover. The first click can select a row or cancel, and keyboard selection still works.
- [x] On Hyprland, verify stationary entry over a row and Cancel, and a truncated title tooltip after movement.

## Construction

- [x] Extend the [session regression](../../tests/session_test.cpp) for both entry points and repeated launcher openings.
- [x] Observe mouse events on the picker window in [Workflow](../../apps/screenshot/workflow.cpp) and bind the [picker controls](../../apps/screenshot/WindowPicker.qml) to its hover state. The filter passes events through to Qt Quick.

## Verification and handoff

- The focused session regression reproduced stationary hover before the fix in both launcher and CLI cases. Both passed after the fix. The launcher case also verified reopening, first-click row selection, keyboard selection, and first-click Cancel.
- `ctest --preset dev -R '^(session|launcher)$' --output-on-failure` passed both suites.
- `task qml-lint` passed with zero warnings. `task test` passed all 9 suites.
- On Hyprland, opened the CLI picker under a stationary pointer over a truncated row and, on a separate opening, over Cancel. Wayland tracing confirmed entry before the first motion event. The row and Cancel stayed unhighlighted until movement. A small move within the row highlighted it and showed the full title in a tooltip while Capture stayed disabled. A small move within Cancel showed its hover feedback.
- Clazy and Cppcheck passed after the session tests switched to const child lists and checked the guarded row pointer before reading hover state. The full `task test` rerun passed all 9 suites.
