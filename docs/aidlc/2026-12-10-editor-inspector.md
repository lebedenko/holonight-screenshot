# Editor tool inspector and anchored pickers

Status: Verified

## Inception

Make tool and selection properties easier to scan and edit in the editor sidebar. The approved plan covers existing annotation properties and preserves the document setters, defaults and saved sidebar visibility. Crop, reset and new annotation properties are outside scope. See the [editor design](../capture.md).

### Acceptance criteria

- [x] The 240 px inspector groups properties by tool and fits seven fill swatches and six stroke swatches in their respective rows at 760 × 520.
- [x] Precise numeric inputs and visual choices reflect the same source-pixel value. Badge drags commit once and support keyboard steps.
- [x] Anchored color and font popovers keep drafts isolated and actions visible. They support keyboard focus and dismissal and close when the editing context changes.
- [x] Applying changed drafts uses existing undo and persistence paths. Recent custom colors are shared across tools for the current editor session.
- [x] Focused editor tests, QML lint, the full suite and whitespace checks pass. Wayland inspection covers both palettes, both sizes, fractional scaling and controlled portal responses.

## Construction

- [x] Grouped properties in [EditorProperties.qml](../../apps/screenshot/EditorProperties.qml) and reused the tool rail metadata. Added [EditorColorProperty.qml](../../apps/screenshot/EditorColorProperty.qml) for color fields and presets.
- [x] Shared placement, scrolling, actions and focus handling in [EditorPropertyPopover.qml](../../apps/screenshot/EditorPropertyPopover.qml). Adapted the [color picker](../../apps/screenshot/EditorColorDialog.qml) and [font picker](../../apps/screenshot/EditorFontDialog.qml).
- [x] Registered both components in the resource bundle and lint target. Updated the editor design and [session tests](../../tests/session_test.cpp).

## Verification and handoff

- The focused color, visual control, font and editor resource cases passed. They cover the swatch rows, transparent fill, precise and visual control synchronization, a single badge drag commit, invalid draft inputs, undo, saved defaults, cross-tool recent colors, outside focus, sidebar and document changes, and shortcut isolation.
- `task qml-lint`, `task test` (10 of 10 CTest targets), `git diff --check` and a clang-format check of the session test passed. The session tests ran outside the sandbox because the fake Wayland server requires local sockets.
- Inspected the inspector and both pickers in a headless Sway Wayland session at 760 × 520 and 1400 × 820 logical pixels with light and dark palettes at 1.25×. The popovers opened below their fields when space allowed and to the left at minimum size, with Apply and Cancel visible.
- Exercised the editor's D-Bus eyedropper against a controlled Screenshot portal service. Success changed the draft preview, portal cancellation preserved it, and a method error displayed the failure message. Closing while pending sent Request.Close. A late response left the reopened picker's draft intact. The installed desktop portal backend was outside this verification run.
