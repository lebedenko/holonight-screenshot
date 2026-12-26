# M6 editor accessibility and interaction polish

Status: Verified

## Inception

Complete [M6](../roadmap.md) in the existing editor controls. Preserve layout, capture, rendering, preferences and the 760 × 520 minimum.

### Acceptance criteria

- [x] Obscure and editor hints have consistent names and shortcuts. Hover and keyboard focus show hints after 500 ms.
- [x] Source-pixel controls announce units and keep px separate from editable three-digit values.
- [x] Oversized font samples scroll on both axes with pointer and keyboard, clamp on changes and reset on reopen.
- [x] At minimum size Enter applies valid field edits and Ctrl+Enter applies picker drafts. Preserve combo selection, invalid drafts, cancellation, focus, undo and defaults.

## Construction

- [x] Update [editor hints](../../apps/screenshot/Editor.qml), the [rail](../../apps/screenshot/EditorToolRail.qml) and [property fields](../../apps/screenshot/EditorProperties.qml).
- [x] Add [preview navigation](../../apps/screenshot/EditorFontDialog.qml) and [shared picker acceptance](../../apps/screenshot/EditorPropertyPopover.qml) for font and [color](../../apps/screenshot/EditorColorDialog.qml) drafts. Bind checkerboard cells to their owning rectangle so resizing during channel edits does not read a detached parent.
- [x] Extend [session tests](../../tests/session_test.cpp) and document workflows in [capture design](../capture.md) and [usage](../USAGE.md).

## Verification and handoff

- Eight focused session cases passed offscreen with local socket access. Coverage includes QAccessible names, shortcut hints and placement, numeric input bounds, preview wheel and key events, keyboard-only application at 760 × 520, validation, focus, undo and saved defaults.
- `task qml-lint`, `task format-check` and `git diff --check` passed.
- `task test` passed all 11 targets. The final run included the Wayland focus wait and preview wheel assertion.
- Live checks used a temporary build of the session fixtures on isolated headless Sway at 125% with synthetic captures. The harness supplied light and dark application palettes and window sizes of 760 × 520 and 1080 × 700. At normal size the picker may fit below the field, so the harness checks either valid placement and clicks the exposed canvas for outside dismissal. Standalone Fusion used a temporary qt.conf with Qt-only QML imports. All eight combinations passed the color, inspector and three font cases using Holonight and Fusion.
