# Screenshot editor keyboard help

Status: Verified

## Inception

Make the editor's keyboard shortcuts discoverable in a modal reference. See the [capture design](../capture.md).

### Acceptance criteria

- [x] The footer help button and plain or Shift-modified question mark open the same dialog when tool and zoom shortcuts are available. The footer height stays stable.
- [x] The reference scrolls at the minimum editor size, lists the tool rail bindings and editing and navigation keys, and displays the platform's primary Copy, Save, Undo, and Redo bindings.
- [x] Close and Escape restore the previously focused control. Tool, zoom, and export shortcuts pause while help is open and resume on dismissal.

## Construction

- [x] Add the footer button and modal reference in [Editor.qml](../../apps/screenshot/Editor.qml), using [the tool rail bindings](../../apps/screenshot/EditorToolRail.qml) and the existing editor shortcuts.
- [x] Document the entry points in the [capture design](../capture.md) and add a focused [Qt Quick session test](../../tests/session_test.cpp).

## Verification and handoff

- The focused `session-test editorKeyboardHelp` passed with the Qt offscreen platform. It covers both entry points, focus restoration, shortcut blocking and resumption, and the minimum window size. The existing editor session test also checks footer height during Crop and verifies that all bundled editor icons load.
- `task qml-lint`, `task format-check`, and `task test` passed. CTest reported 9 of 9 suites passing.
- In a 760 × 520 editor on Hyprland, Shift+/ sent through the Wayland input stack with `ydotool` opened the dialog and Escape dismissed it. Scrolling exposed the Editing section, including Ctrl+C, Ctrl+S, Ctrl+Z, and Ctrl+Y from Qt and the Ctrl+U and Ctrl+R aliases.
