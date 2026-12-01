# Add j and k navigation to the window picker

Status: Verified

## Inception

Support unmodified `j` and `k` while the window list has keyboard focus in the launcher and CLI picker. Use the existing arrow-key selection rules. See the [capture design](../capture.md).

### Acceptance criteria

- [x] With the list focused, `j` moves down and `k` moves up in both entry points. Modified presses leave the selection alone.
- [x] With no selection, `j` selects the first row and `k` selects the last row. Repeated presses stop at the list boundaries.
- [x] The existing arrow-key assertions continue to pass.

## Construction

- [x] Add the [list key handler](../../apps/screenshot/WindowPicker.qml) and update the [capture design](../capture.md).
- [x] Extend the [shared picker session regression](../../tests/session_test.cpp), including launcher reopen checks.

## Verification and handoff

- `QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= build/dev/tests/session-test pickerSelectionSurvivesTitleChanges` passed for launcher and CLI. The run used the Wayland fixture outside the sandbox.
- `task test` passed all 9 suites.
- `git diff --check` passed.
