# Split the screenshot editor and window picker

Status: Verified

## Inception

Extract the editor properties, canvas, tool rail, and launcher window picker into focused QML components. Preserve the existing layouts, palette, accessibility labels, keyboard behavior, resource entry points, and C++ interfaces. The region preview is outside scope. See the [capture design](../capture.md).

### Acceptance criteria

- [x] The new components load through the existing editor and launcher resource URLs and are covered by QML lint.
- [x] Existing session and launcher checks pass for zoom, rail sizing, crop, inline text, and picker focus and confirmation.
- [x] Undo leaves the document unchanged while a numeric property input has focus and works again after focus moves away.

## Construction

- [x] Extract [EditorProperties](../../apps/screenshot/EditorProperties.qml).
- [x] Extract [EditorCanvas](../../apps/screenshot/EditorCanvas.qml).
- [x] Extract [EditorToolRail](../../apps/screenshot/EditorToolRail.qml).
- [x] Extract [WindowPicker](../../apps/screenshot/WindowPicker.qml).
- [x] Register the components in the [launcher resources](../../apps/screenshot/launcher.qrc) and [QML lint target](../../CMakeLists.txt).
- [x] Add the [session regression check](../../tests/session_test.cpp) for Undo with the stroke-width input focused and after focus moves away.

## Verification and handoff

- `task qml-lint` passed with zero warnings.
- `task test -- -R '^(launcher|session)$'` passed both suites, including the new Undo regression.
- `task format-check` and `git diff --check` passed.
- Full `task test` passed all 9 suites in 35.49 seconds.
- Compared the original and extracted QML to confirm that existing object names, accessibility labels, and visible strings were retained.
