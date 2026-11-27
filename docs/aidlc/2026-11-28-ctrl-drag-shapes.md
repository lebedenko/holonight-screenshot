# Ctrl-drag for squares and circles

Status: Verified

## Inception

Add a Ctrl gesture for drawing new Rectangle and Ellipse annotations. See the [editor usage guide](../../README.md#review-and-annotate-a-capture).

### Acceptance criteria

- [x] Ctrl updates the preview immediately while the pointer is still. The modifier at mouse release determines the committed shape.
- [x] Constrained shapes keep their starting corner and drag directions, use the longer axis, and shrink to fit the image or crop. Axis-aligned drags extend down or right when there is room and use the opposite direction at the edge.
- [x] A click creates no shape. Ordinary drags and undo and redo retain their existing behavior.

## Construction

- [x] Share constrained geometry between preview and commit in the [editor document](../../apps/screenshot/editor_document.cpp).
- [x] Forward pointer and Ctrl key events from the [canvas](../../apps/screenshot/EditorCanvas.qml) and describe the gesture in the [usage guide](../../README.md#review-and-annotate-a-capture).
- [x] Add [document](../../tests/editor_test.cpp) and [Qt Quick session](../../tests/session_test.cpp) regression tests.

## Verification and handoff

- `ctest --preset dev -R '^(editor|session)$'` passed both suites with Wayland test sockets enabled outside the sandbox.
- `task qml-lint` passed with zero warnings. `task format-check` and `git diff --check` passed.
- `task test` passed all 9 suites outside the sandbox.
- Pending optional live compositor smoke check for physical keyboard and pointer input. The offscreen Qt Quick session test exercised stationary Ctrl toggles and both release modifier states.
