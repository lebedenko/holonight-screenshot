# M4 — Canvas navigation

Status: Verified

## Inception

Keep the working point visible when zooming and let users pan without switching tools or editing marks. Preserve existing zoom levels, layout, shortcuts and export behavior. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Ctrl+Wheel steps from Fit and explicit levels, accumulates small deltas and preserves the nearest source point within viewport bounds. Ordinary and Shift scrolling still work.
- [x] Toolbar, dropdown and keyboard zoom preserve the center within one logical pixel. Fit centers both axes.
- [x] Middle drag pans with every idle tool, including over handles and margins. Editing, focus and dialog guards block navigation. Cancellation restores interaction.
- [x] Navigation preserves marks, selection, history, dirty state and export pixels. Help lists both gestures.
- [x] Automated and controlled Wayland checks cover the supported sizes, crops and scaling. Record physical input coverage separately.

## Construction

- [x] Implement local navigation in [EditorCanvas](../../apps/screenshot/EditorCanvas.qml) and route [editor](../../apps/screenshot/Editor.qml) controls.
- [x] Update help, [usage](../USAGE.md) and design.
- [x] Extend [session tests](../../tests/session_test.cpp).

## Verification and handoff

### Automated checks

- Built development targets with `cmake --build --preset dev --target session-test editor-test`.
- Qt Basic with Inter and the installed Holonight style each passed the focused session run (15 passes including initialization and cleanup). Cases covered wheel steps, anchor coordinates, panning, editing guards, help, annotation resizing, constrained shapes, text editing and in-flight copy.
- With local sockets, Qt Basic and Inter, `task test -- -R '^(editor|session)$'` passed 2/2. Updated the Select pan test to assert the centered positions. Repository timeouts are unchanged.
- With the same environment, `task test` passed all 11 targets. `task qml-lint`, `task format-check` and `git diff --check` passed.

### Controlled Wayland checks

Ran standalone Qt Quick with Fusion and software rendering on headless Sway at 125% scale. The run used temporary preferences, controlled images and synthetic Qt window input. The focused run including sidebar toggling passed (16 passes including initialization and cleanup). The copy helper held the export open while the test zoomed and panned. Its decoded PNG matched the pre-navigation snapshot including color space.

A temporary instrumented build rendered a numbered grid and a yellow marker on cropped portrait and landscape images at 760 × 520 and 1400 × 820. Captured frames at Fit, 100%, 200%, 400% and with a selected rectangle. The tests checked the anchor coordinates, boundary clamping, grab loss, subsequent edits and panning over handles.

Zooming at the marker from 100% to 400% kept the targeted source point under the pointer. At both sizes, saved PNGs decoded to identical pixels before and after zoom and middle drag. Sway reported a missing IPC reply during compositor shutdown after the tests passed.

### Physical input

No physical mouse or trackpad was available. Wheel and drag coverage used synthetic events, including pixel-only deltas and scroll phases.
