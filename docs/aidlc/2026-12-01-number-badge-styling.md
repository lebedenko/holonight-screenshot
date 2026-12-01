# Match Number badges to Annotation Box styling

Status: Verified

## Inception

Apply the Annotation Box tint to circular and rounded-square Number badges in the editor and PNG exports. Keep the existing badge bounds, digit typography, drag geometry, and selection behavior. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Both shapes have a two-source-pixel solid outline, dark tinted interior, and centered white digits. Small badges retain space for the tint.
- [x] Drag frames retain transparent interiors. Preview matches commit, and zoomed crop placement and undo/redo continue to work.
- [x] Both shapes are visually legible on light and dark content, and the exported PNG matches the editor raster.

## Construction

- [x] Share the Annotation Box tint calculation and update Number badge painting in [editor_document.cpp](../../apps/screenshot/editor_document.cpp).
- [x] Cover both badge shapes in [editor_test.cpp](../../tests/editor_test.cpp) and verify zoomed crop placement and PNG parity in [session_test.cpp](../../tests/session_test.cpp).

## Verification and handoff

A temporary offscreen Qt Quick fixture rendered both badge shapes as clicks and drags over light and dark backgrounds. Visual inspection confirmed the outlines, tinted interiors, centered white digits, and transparent frame interiors. A 100% editor canvas grab matched the PNG written by the editor Save action pixel for pixel. The fixture was removed after verification.

- `task test -- -R '^(editor|session)$'` passed both suites. The Wayland fixture required local socket access outside the sandbox.
- `task test` passed all nine suites.
- `task format-check` and `git diff --check` passed.
