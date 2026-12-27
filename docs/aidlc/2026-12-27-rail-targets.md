# M12 — Rail targets

Status: Verified

## Inception

Keep all thirteen rail actions accessible at minimum size.

### Acceptance criteria

- [x] Measure default and enlarged fonts, preserve 44 width and 24–44 height, scroll only on overflow.

## Construction

- [x] Adapt spacing first and reveal focused tools.

## Verification and handoff

EditorToolRail.qml retains 4-pixel gaps while the buttons fit. Below 329 pixels of rail height the Flickable scrolls. Session tests exercise every tool, Crop and history, including 350 and 300 pixel rail heights and focus travel. Editor, focused Fusion session tests, format and QML lint passed. Before adjustment, 760 × 520 gave 44 × 27 with default controls and 44 × 26 with a 24-point footer action. Private Sway at 1.25× measured 44 × 27 at 760 × 520 with both 12 and 20 point application fonts and 44 × 44 at 1536 × 864. Space drag moved the viewport 20 logical pixels without creating undo history. A separate forced-DPI run changed logical screen geometry and failed fixed zoom and 700-height assertions, so the enlarged-font measurement used setPointSizeF on the application font instead.
