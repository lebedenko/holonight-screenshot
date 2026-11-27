# Pan zoomed screenshots with Select

Status: Verified

## Inception

Allow users to navigate an enlarged screenshot using the Select tool.

### Acceptance criteria

- Blank-image clicks clear selection and left drags move the image with the pointer.
- Annotation clicks select and annotation drags still move the annotation.
- Arrows and H/J/K/L navigate in 40 logical pixel steps with repeat. Focused controls retain their handled keys. Keyboard panning is disabled outside idle Select, during text input, and while the zoom popup is open.
- Each axis clamps independently and stays centered when it fits. Zoom and resize clamp existing offsets.
- Panning preserves the rendered image and undo state.

## Construction

- [x] Route Select misses to viewport dragging and share the offset clamp with wheel and keyboard movement in [EditorCanvas.qml](../../apps/screenshot/EditorCanvas.qml).
- [x] Handle directional keys after focused controls in [Editor.qml](../../apps/screenshot/Editor.qml). Focus the canvas on pointer press so a previously focused zoom picker releases the arrow keys.
- [x] Add the `selectPansZoomedEditor` Qt Quick session test in [session_test.cpp](../../tests/session_test.cpp).

## Verification and handoff

- `QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= build/dev/tests/session-test selectPansZoomedEditor` passed. The test covers drag direction, both keyboard mappings, zoom picker focus, all four edges, single-axis overflow, Fit, annotation selection and movement, and preservation of the rendered image and undo/redo state.
- `task qml-lint` passed with zero warnings.
- `task test` passed all nine suites.
- `QT_QPA_PLATFORM=wayland build/dev/tests/session-test selectPansZoomedEditor` passed in a running editor window on Hyprland using QtTest-generated mouse and keyboard events.
- Physical-device input was not exercised.
