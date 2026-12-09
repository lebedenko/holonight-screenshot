# Protect unsaved editor edits

Status: Verified

## Inception

Guard manual close requests in the standalone editor. See the [editor usage](../../README.md).

### Acceptance criteria

- Toolbar and window close prompt once for unexported changes or active text, crop, or drawing. Keep editing has default focus, and dismissal restores focus and preserves the work.
- Capture and successful exports establish the clean baseline. Undo and redo follow committed states. Failed and canceled exports preserve the baseline.
- Clean close and confirmed discard retain launcher and CLI routing. Existing export and Escape behavior is preserved.

## Construction

- [x] Give [document history](../../apps/screenshot/editor_document.cpp) state IDs and update the baseline on successful exports in [Workflow](../../apps/screenshot/workflow.cpp).
- [x] Route both close controls through Workflow and show the confirmation in [Editor.qml](../../apps/screenshot/Editor.qml).
- [x] Update usage and cover state identity in the [document tests](../../tests/editor_test.cpp) and close and export behavior in the [session tests](../../tests/session_test.cpp).

## Verification and handoff

- `task test -- -R '^(editor|session)$'` passed with the offscreen Qt platform and the mock Wayland session. Coverage includes capture and export baselines, undo and redo, failed Copy and Save, canceled Save, both close controls, repeated requests, focus restoration, and preservation of committed edits and active text, crop, and drawing operations.
- `task test` passed all 10 CTest suites. `task qml-lint` passed with zero warnings.
- Release qualification, performance profiling, and README screenshots are deferred by the approved plan.
