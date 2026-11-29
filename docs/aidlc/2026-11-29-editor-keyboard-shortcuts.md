# Screenshot editor keyboard shortcuts

Status: Implemented

## Inception

Add keyboard access to editor tools, zoom, and history using the approved bindings. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Every tool and Crop are reachable by shortcut. Plain L still pans right, and Shift+L selects Line.
- [x] Tool and zoom shortcuts respect busy state, editable focus, and open editor popups.
- [x] Keyboard zoom follows the toolbar steps and limits, accepts both Plus forms in Qt Quick session tests, and resets to Fit with Ctrl+0.
- [x] Ctrl+U and Ctrl+R work alongside platform Undo and Redo without editing document history while a field has focus.
- [ ] Check both physical Plus-key combinations on Wayland.

## Construction

- [x] Add [tool shortcuts](../../apps/screenshot/EditorToolRail.qml), [editor zoom and history shortcuts](../../apps/screenshot/Editor.qml), and [property popup state](../../apps/screenshot/EditorProperties.qml).
- [x] Document the bindings in the [capture design](../capture.md) and add [Qt Quick session coverage](../../tests/session_test.cpp).

## Verification and handoff

- `task test -- -R '^session$'` passed with access to the local Wayland test sockets.
- `task qml-lint` and `task format-check` passed.
- `task test` passed all 9 CTest suites.
- `git diff --check` passed.
- The session tests exercised Ctrl+Plus and Ctrl+Shift+Plus as Qt key events. The physical Wayland check remains pending because the execution environment exposes no keyboard input device.
