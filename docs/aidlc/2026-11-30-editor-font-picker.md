# Editor font picker

Status: Verified

## Inception

Text, Annotation Box, and Number need a shared font picker in the properties sidebar. The picker follows the color dialog and uses the editor's source-pixel font sizing.

### Acceptance criteria

- The font list has a visible rounded frame consistent with the sample area.
- The dialog seeds from the current tool or selected mark, supports family search, exact font weight, italic, and a live sample.
- Text and Annotation Box accept sizes from 1 to 256 source pixels. Number keeps its sidebar badge size and displays digits at half the diameter.
- OK applies the draft together. Invalid size disables OK. Cancel and Escape discard the draft, editor shortcuts remain suspended, and focus returns to the Font button.
- Selected edits undo in one step, preserve Text and Number geometry, and reflow Annotation Box around its pinned tip and preferred center. Unchanged acceptance adds no history.
- Tool defaults persist independently of selected marks, with existing INI values and TOML fallbacks supported.

## Construction

- [x] Add the [font dialog](../../apps/screenshot/EditorFontDialog.qml), connect it to the [properties sidebar](../../apps/screenshot/EditorProperties.qml), and suspend [editor shortcuts](../../apps/screenshot/Editor.qml) while the dialog is open.
- [x] Apply font edits together in the [editor document](../../apps/screenshot/editor_document.cpp) and persist changed tool defaults through [workflow settings](../../apps/screenshot/workflow.cpp).
- [x] Update the [configuration documentation](../../README.md) and cover the behavior in the [editor](../../tests/editor_test.cpp) and [session](../../tests/session_test.cpp) tests.
- [x] Frame the scrollable family list without changing its controls or layout footprint.

## Verification and handoff

- Hyprland at 760 × 520 logical pixels with a synthetic capture and Fusion controls in light and dark palettes. Confirmed the rounded surface and visible footer, Tab and arrow-key font navigation, keyboard access to OK, Escape dismissal for Number, and disabled OK for an invalid Annotation Box size.
- `task qml-lint`, `task format-check`, and `git diff --check` passed.
- The focused editor and session tests passed for all three tools. They cover draft isolation, invalid input, Cancel and Escape, focus restoration, shortcut suppression, one-step undo/redo, geometry, and per-tool defaults loaded by a fresh workflow.
- `task test` passed all nine CTest suites.

### Font list frame follow-up

- QML lint, the three focused font picker session cases, and a dark-palette Hyprland check at 760 × 520 passed. Confirmed the frame surrounds the scrolling area, arrow keys still update the preview, and the footer remains visible.
- The full `task test` rerun passed all nine suites.

### Cppcheck follow-up

Initialize the font fixture integers so the existing Cppcheck gate passes with the same explicit test cases.

Standalone Cppcheck and the full `task check` gate both passed.
