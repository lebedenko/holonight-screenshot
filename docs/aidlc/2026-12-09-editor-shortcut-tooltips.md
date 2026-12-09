# Editor shortcut tooltips

Status: Verified

## Inception

Show existing shortcuts in tool, crop, history, Copy, Save, and zoom tooltips. Preserve accessible names and the placement hint for Annotation Box.

## Construction

- [x] Shared drawing and crop bindings with keyboard help in the [tool rail](../../apps/screenshot/EditorToolRail.qml).
- [x] Used the editor’s shortcut text for Copy, Save, history, and zoom in the [editor UI](../../apps/screenshot/Editor.qml).

## Verification and handoff

- The focused session tests passed. They verify Line hover text and position, Annotation Box’s shortcut and placement hint, Obscure, Crop, and the history aliases. Existing keyboard help and shortcut tests passed.
- `task test` passed all 10 suites. `task qml-lint` passed.
