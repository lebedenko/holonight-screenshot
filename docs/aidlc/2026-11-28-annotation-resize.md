# Resize annotations with Select

Status: Verified

## Inception

Extend Select to resize rectangles, ellipses, blur regions, lines, and arrows using on-canvas handles. See the [capture design](../capture.md).

### Acceptance criteria

- Box marks expose eight fixed-size handles. Dragging a handle changes only its edges, within the source image and without crossing the fixed edges.
- Lines and arrows expose endpoint handles. The untouched endpoint stays fixed, the arrowhead follows the tip, and coincident endpoints retain the last valid geometry.
- Preview updates during the drag in the existing compositing order. Release commits one undo step, cancellation restores the original geometry, and a click adds no history.
- Handles take priority over selection movement and panning and map correctly under zoom and crop.

## Construction

- [x] Extend the [document resize gesture](../../apps/screenshot/editor_document.cpp) and add [canvas handles](../../apps/screenshot/EditorCanvas.qml).
- [x] Cover geometry and history in [document tests](../../tests/editor_test.cpp) and pointer mapping and cancellation in a [Qt Quick session test](../../tests/session_test.cpp).

## Verification and handoff

- Focused editor and session suites passed with `ctest --preset dev -R '^(editor|session)$' --output-on-failure`. The session suite required running outside the sandbox to bind its Wayland socket.
- `task qml-lint`, `task format-check`, and `git diff --check` passed.
- `task test` passed all 9 suites outside the sandbox.
