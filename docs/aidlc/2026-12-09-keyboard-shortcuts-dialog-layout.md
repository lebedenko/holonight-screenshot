# Refine the Keyboard shortcuts dialog

Status: Implemented

## Inception

Refine the existing editor dialog so shortcut groups are easy to scan and the title and Close button stay visible as the list scrolls. Scope is limited to dialog presentation in [Editor.qml](../../apps/screenshot/Editor.qml). See the [original keyboard help change](2026-11-29-editor-keyboard-help.md).

### Acceptance criteria

- [x] The title is left-aligned and Close is right-aligned in fixed, theme-tinted bars with 1 logical pixel dividers.
- [x] Tools, Navigation, and Editing use semibold headings on tinted strips, 16 logical pixels between groups, and right-aligned badges with one complete combination per badge. The pan hint stays plain text.
- [x] The list has 20 logical pixel horizontal and 16 logical pixel vertical insets, plus scrollbar width and an 8 logical pixel gap. Long labels wrap without clipping or horizontal scrolling.
- [x] Shortcut wording, order, bindings, and modality stay intact. The last row scrolls fully into view, and both Close and Escape restore prior focus.
- [ ] Verify at the 760 × 520 minimum editor size and the screenshot reference size.
- [x] Round the popup's four outer corners and align the tinted bars with the rounded border.

## Construction

- [x] Update the fixed bars and scrolling groups using the editor palette and inherited theme font.
- [x] Run QML lint, the session tests, and the full suite in that order.
- [x] Inspect offscreen renders at the minimum and fallback editor sizes.
- [x] Match the 8 logical pixel corner radius of the editor's color dialog and verify the popup visually.

## Verification and handoff

- `task qml-lint` passed with zero warnings.
- `task test -- -R '^session$'` passed after running outside the sandbox so that the Wayland test fixture could bind its local sockets. The keyboard help test covers modality, shortcut suppression, and focus restoration after Close and Escape.
- The full `task test` suite passed outside the sandbox (10 of 10 tests).
- Inspected offscreen Qt renders at the top and bottom of the list at 760 × 520. The final row was fully visible after scrolling and the title and Close button stayed in place. The offscreen check also confirmed focus restoration and that the list did not overflow horizontally.
- Inspected the full list at the editor's 1600 × 900 fallback size. The plan attachment did not include the reference screenshot, so verification at its exact size remains pending.
- After rounding the corners, QML lint, the session suite, and all 10 full-suite tests passed again. Offscreen renders at 760 × 520 and 1600 × 900 showed that all four corners follow the border and the tinted bars fit within it.
