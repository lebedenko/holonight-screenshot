# Window picker geometry

Status: Verified

## Inception

On Hyprland, reusing the mapped launcher at a larger size can clip the picker buttons until focus changes. Give the picker its own window for both launcher and CLI capture. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Both buttons fit on first show and reopening at 460 × 380, including direct CLI startup.
- [x] The list gets initial focus, and keyboard shortcuts and disabled Capture for an empty list work.
- [x] Cancel, Escape, and closing restore the launcher or exit the CLI with status 2.
- [x] Confirmation hides the picker synchronously before capture synchronizes with Wayland.

## Construction

- [x] Show the [launcher](../../apps/screenshot/Launcher.qml) only on its own page. Reset the independent [picker](../../apps/screenshot/WindowPicker.qml) to its default size while hidden, focus the list, and hide synchronously on departure from the picker page.
- [x] Update the [launcher tests](../../tests/launcher_test.cpp) to drive the separate picker and cover button geometry, focus, cancellation, and synchronous hiding.

## Verification and handoff

- Focused CTest run passed for launcher and session. The launcher tests cover button bounds on first show and reopening, initial focus, disabled Capture for an empty list, Return and keypad Enter, and launcher restoration after all three cancellation paths.
- `task qml-lint` passed with zero warnings. The changed C++ file passed `clang-format --dry-run --Werror`.
- `task test` passed all 9 tests.
- On Hyprland, both buttons were visible without refocusing on the first and second launcher openings and on direct `--target window` startup. All three openings mapped at 460 × 380. Clicking Cancel restored the launcher. Confirming the test window from the CLI hid the picker and produced a PNG of the selected window. CLI Cancel, Escape, and window close each exited with status 2.
