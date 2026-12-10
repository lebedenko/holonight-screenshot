# Rounded corners for the discard confirmation

Status: Implemented

## Inception

The editor’s “Discard changes?” confirmation uses a square background. Match the rounded outline of the editor’s Keyboard shortcuts dialog.

### Acceptance criteria

- [ ] The discard confirmation has an 8-pixel radius on all four corners.
- [x] Keep editing, Escape, and Discard changes retain their existing behavior.

## Construction

- [x] Give the discard confirmation in [Editor.qml](../../apps/screenshot/Editor.qml) a rounded, palette-aware background.

## Verification and handoff

- `task test` passed all 10 suites outside the sandbox. The sandboxed session test could not create its local Wayland sockets.
- The focused `editorCloseConfirmation` test passed for committed edits, text drafts, crop drafts, and drawings in progress.
- Source review confirmed the 8-pixel radius on the background rectangle. Visual inspection on a live compositor remains pending.
