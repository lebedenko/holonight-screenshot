# Transparent, resizable text boxes

Status: Verified

## Inception

Text annotations need transparent inline editing and resizable bounds without changing their font size. This change covers text annotation rendering, overlays, and the editor's gesture and undo lifecycle.

### Acceptance criteria

- [x] Inline and exported text wrap and clip within the same 4 source-pixel inset. The click-created box fits two lines.
- [x] Draft and selected text boxes have eight fixed-screen-size handles. Resizing keeps the opposing edges fixed and honors the source image bounds and 9 px minimum where possible.
- [x] Draft resizing preserves typing and focus. Applying text and geometry is a single undo step, including when only geometry changes. Selected resize, undo, redo, and cancellation preserve the expected image.

## Construction

- [x] Share the inset between rendering and inline editing, and suppress committed glyphs in the editing preview in the [document renderer](../../apps/screenshot/editor_document.cpp).
- [x] Reuse crop handle styling and extend the document gesture lifecycle for text bounds in the [canvas](../../apps/screenshot/EditorCanvas.qml) and [document](../../apps/screenshot/editor_document.h).
- [x] Extend the [document tests](../../tests/editor_test.cpp) and [Qt Quick session test](../../tests/session_test.cpp).

## Verification and handoff

- `task test -- -R '^(editor|session)$'` passed both suites with Wayland test socket access. The document tests cover transparent pixels, reflow, clipping, geometry-only commits, resize bounds, undo, redo, and cancellation.
- `task qml-lint` passed with zero warnings.
- `task test` passed all nine suites with Wayland test socket access.
- `QT_QPA_PLATFORM=wayland QT_QPA_PLATFORMTHEME= build/dev/tests/session-test editorSavesOnlyOnRequest` passed on the active Hyprland compositor. Qt Test drove a draft edge and a selected corner at 150% zoom, checked that typing continued after the draft drag, and checked that committed rendering changed only after applying the edit or releasing the selected handle.
- `task format-check` and `git diff --check` passed.
