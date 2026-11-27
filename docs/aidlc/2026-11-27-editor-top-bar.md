# Screenshot editor top bar

Status: Verified

## Inception

Update the editor toolbar using the [showcase mockup](../mockups/showcase.png) as the reference for the joined zoom buttons. Replace the toolbar Crop button with a labeled zoom control and give Copy and Save bundled outline icons.

### Acceptance criteria

- [x] The toolbar reads Zoom icon, Zoom label, dropdown, then joined minus and plus segments. Crop is available from the tool rail.
- [x] Both 44-pixel segments match the dropdown height and share a rounded outline and thin divider. Each retains its accessible name, keyboard focus, zoom step, and disabled state.
- [x] Zoom, Copy, and Save icons load without an icon theme. Copy and both Save labels retain their export behavior and shortcuts.
- [x] The toolbar fits at minimum width in light and dark palettes, including hover, pressed, keyboard focus, and disabled states.

## Construction

- [x] Update the [editor toolbar](../../apps/screenshot/Editor.qml) and bundle the new icons in the [Qt resource manifest](../../apps/screenshot/launcher.qrc).
- [x] Extend the [editor session check](../../tests/session_test.cpp) for the toolbar icons, segment geometry, keyboard zoom, and exports.

## Verification and handoff

- `ctest --preset dev -R '^session$'` passed with Unix socket access. The editor session checks bundled icon loading with theme search disabled, toolbar Copy and fixed-path Save, keyboard zoom, zoom limits, and tool-rail crop.
- `task qml-lint` passed with zero warnings.
- Reviewed offscreen toolbar captures at 760 × 520 with Qt Basic controls and light and dark editor palettes. Verified alignment and fit, the shared border and divider, hover, pressed, keyboard focus on each segment, and the disabled icon. The session also checks that each segment is 44 pixels wide and matches the dropdown height.
- `task test` passed all nine suites.
