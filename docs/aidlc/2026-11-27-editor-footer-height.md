# Keep the annotation editor footer height constant

Status: Verified

## Inception

Entering Crop mode can resize the footer and shift the canvas viewport. Reserve enough footer height for the existing action buttons and Show guides checkbox at the active Qt style and font size. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Footer and canvas viewport heights stay constant when entering Crop mode, canceling with Escape, and applying with Enter after layout settles.
- [x] Apply and Cancel remain visible in Crop mode, fit inside the footer, and work without shifting the viewport.

## Construction

- [x] Extend the [editor session test](../../tests/session_test.cpp) and reproduce the resize with Qt Quick Basic. The fixture enlarges the Apply font because Basic gives buttons and checkboxes the same minimum height at the default font size.
- [x] Set the [footer minimum height](../../apps/screenshot/Editor.qml) from all four action buttons and Show guides.

## Verification and handoff

- Ran `QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= QT_QUICK_CONTROLS_STYLE=Basic build/dev/tests/session-test editorSavesOnlyOnRequest`. Before the fix, the footer grew from 40 to 56 px on entering Crop mode. After the fix, the footer and viewport heights matched their initial values after entering Crop mode, canceling with Escape, and applying with Enter.
- `task test` passed all 9 suites. `task format-check` and `git diff --check` passed.
- Opened the editor on Hyprland with a synthetic 2560 × 1600 image. Apply and Cancel were fully visible within the footer. Clicking Cancel returned to Annotation mode at 2560 × 1600. Dragging a crop and clicking Apply returned to Annotation mode at 1424 × 907. Window captures at 1× showed the same viewport top and bottom edges before, during, and after cropping.
