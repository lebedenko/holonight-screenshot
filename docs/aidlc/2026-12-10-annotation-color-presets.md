# Move annotation color presets into the sidebar

Status: Verified

## Inception

The annotation editor requires opening a dialog to select a preset. Move the six
existing colors into the tool settings sidebar and keep the custom picker for
editing arbitrary colors. The sidebar keeps its existing width.

### Acceptance criteria

- [x] Fill, Stroke, and Color offer immediate preset selection by mouse and keyboard.
- [x] Selection feedback follows the document color, including alpha, after tool
  switches, selection changes, and undo or redo. Clear leaves Fill unselected.
- [x] The custom picker retains initialization, alpha, color fields, screen sampling,
  acceptance, cancellation, and focus restoration.
- [x] Controls fit at 760 × 520 and are legible and keyboard-focusable in light and dark palettes.

## Construction

- [x] Added presets to the [sidebar](../../apps/screenshot/EditorProperties.qml),
  bundled a [palette icon](../../apps/screenshot/icons/palette.svg), and moved
  presets out of the [dialog](../../apps/screenshot/EditorColorDialog.qml).
- [x] Updated the [editor session test](../../tests/session_test.cpp) and
  [capture design](../capture.md).

## Verification and handoff

- The focused editor session test passed outside the sandbox. It checks mouse
  and keyboard activation, tool defaults and selected marks, Clear, selection
  feedback across undo and redo, custom color acceptance and cancellation,
  alpha, focus restoration, and control bounds at 760 × 520.
- The focused save session test passed after adding the palette icon to its
  bundled icon inventory.
- `task qml-lint` passed.
- Reviewed offscreen Qt Quick renders using light and dark palettes. The preset
  checkmark, selection ring, custom color preview, and keyboard focus outline
  were visible in both. Image #2 was unavailable with the plan, so the visual
  check used the plan’s written description.
- `task test` passed all 10 suites outside the sandbox.
- `git diff --check` passed.
