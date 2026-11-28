# Annotation Box

Status: Verified

## Inception

Add a callout tool beside Text. One mark contains a tinted, auto-sized label and a curved leader with a pinned arrow tip. Use the two callouts in the [showcase](../mockups/showcase.png) as the visual reference.

### Acceptance criteria

- [x] Click a target near a crop edge or drag up or down from it. The label fits the available crop, grows during typing, and stays clear of the target when space allows.
- [x] Enter applies, Shift+Enter adds a line break, and Escape cancels. Empty drafts create no mark.
- [x] Select hits the label and curved leader. Moving the label preserves the tip, dragging the tip retargets it, and double-clicking edits the text. Completed changes support undo and redo.
- [x] Verify the QML flow at 200% with a nonzero crop origin, compare both showcase callouts, and check Copy and Save.
- [x] Run the focused editor and session suites, QML lint, and the full suite.

## Construction

- [x] Add the callout mark, placement, rendering, and editing in the [editor document](../../apps/screenshot/editor_document.cpp).
- [x] Wire up the [rail](../../apps/screenshot/EditorToolRail.qml), [color defaults](../../apps/screenshot/workflow.cpp), and [inline editor](../../apps/screenshot/EditorCanvas.qml).
- [x] Add focused [document](../../tests/editor_test.cpp) and [session](../../tests/session_test.cpp) coverage.

## Verification and handoff

- `task test -- -R 'editor|session'` passed with local Wayland socket access. Document tests covered crop edges, wrap and growth, cancellation, curved-stroke selection, pinned-tip movement, retargeting, and history. The offscreen session test drove the actual QML mouse and keyboard flow at 200% with a crop origin of (20, 25). Copy and Save were blocked during the draft and produced identical PNG pixels for the committed callout.
- Rendered “Selected project” and “Open project\nin terminal” against a neutral background using approximate showcase coordinates. Compared both orientations with the showcase. The labels stayed on their intended sides, the leaders curved toward their pinned targets, and the filled heads followed the end tangents.
- `task qml-lint`, `task format-check`, and `git diff --check` passed.
- `task test` passed all 9 suites with local Wayland socket access.
