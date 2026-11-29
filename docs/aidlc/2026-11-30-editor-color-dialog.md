# Theme the editor color picker

Status: Verified

## Inception

Replace the annotation color picker with an editor-modal Qt Quick Controls dialog styled like Keyboard Shortcuts.

### Acceptance criteria

- [x] Stroke and fill start from the current color, with clear fill seeded from stroke. OK commits through the existing undoable property path.
- [x] Plane, hue, alpha, preview, and Hex/RGB/HSV/HSL inputs share the draft. Invalid input blocks acceptance. Cancel and Escape discard it and restore swatch focus. Editor shortcuts are suspended.
- [x] The footer fits at minimum size. The screen eyedropper applies opaque sRGB on success, preserves the draft on cancellation, and reports failures inline.

## Construction

- [x] Register [EditorColorDialog.qml](../../apps/screenshot/EditorColorDialog.qml) and integrate it with the [property swatches](../../apps/screenshot/EditorProperties.qml) and [editor shortcuts](../../apps/screenshot/Editor.qml).
- [x] Add asynchronous portal request handling to [Workflow](../../apps/screenshot/workflow.cpp). Subscribe to the predicted response path before dispatch and use the empty parent identifier because the editor has no Wayland window export. [Portal request lifecycle](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Request.html) · [Window identifiers](https://flatpak.github.io/xdg-desktop-portal/docs/window-identifiers.html)
- [x] Add a focused [editor session test](../../tests/session_test.cpp) for stroke and fill, validation, undo, cancellation, focus, and shortcut suppression.

## Verification and handoff

- The focused `editorColorDialogEditsSelectionAndRestoresFocus` session test passed.
- `task qml-lint`, `git diff --check`, and the formatting check for the touched C++ files passed.
- `task test` passed all nine CTest entries.
- On Hyprland at 760 × 520 logical pixels, both footer buttons were fully visible and used the same themed style as the Keyboard Shortcuts dialog's Close button.
- The installed portal returned an opaque sample and updated the draft. Escape during a portal interaction preserved the draft. A separate editor process with an unavailable session bus displayed the inline error while leaving manual input available.
- On Hyprland, changing the red channel in RGB updated the plane and preview. Switching to HSV and HSL showed the corresponding values for the edited draft.
