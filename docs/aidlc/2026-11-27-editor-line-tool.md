# Editor rail and straight line annotations

Status: Verified

## Inception

Update the screenshot editor tool rail and add straight line annotations using the [editor document and compositor](../capture.md).

### Acceptance criteria

- [x] Select uses an optically centered, outlined classic mouse pointer.
- [x] Tool rail hints open beside the right edge of the hovered button.
- [x] Line previews and commits a straight stroke in any direction with configurable color and width.
- [x] Lines can be selected, moved, edited, deleted, undone, redone, and exported. Clicking without dragging creates no mark.

## Construction

- [x] Update [rail](../../apps/screenshot/EditorToolRail.qml) icons and tooltip positioning.
- [x] Add Line to the [editor document](../../apps/screenshot/editor_document.cpp) and [stroke controls](../../apps/screenshot/EditorProperties.qml).
- [x] Extend the [editor](../../tests/editor_test.cpp) and [Qt Quick session](../../tests/session_test.cpp) tests.

## Verification and handoff

Line sits next to Arrow and takes its initial width from the existing annotation stroke-width setting.

- `task qml-lint`, `task format-check`, and `task license-check` passed.
- The focused editor and session tests passed outside the sandbox. The session test checks rail icon loading, tooltip placement at the minimum editor size, and access to Line stroke controls.
- `task test` passed all 9 tests outside the sandbox, where the test Wayland server could bind its local socket.
- After the outlined pointer was shifted slightly right and up for optical centering, `task test -- -R '^session$'` passed and confirmed the revised SVG loads.
- No manual visual check on a live compositor was performed.
