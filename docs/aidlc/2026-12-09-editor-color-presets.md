# Editor color presets

Status: Verified

## Inception

Add six named swatches to the stroke and fill dialog. They must update draft fields, support keyboard acceptance and cancellation, and fit at 760 × 520.

## Construction

- [x] Added six preset buttons wired to the existing draft updater in the [color dialog](../../apps/screenshot/EditorColorDialog.qml).

## Verification and handoff

- The focused session tests passed. At minimum size, the dialog contents fit. Tab and Space select Cyan and cancel the stroke draft, then select Yellow and apply it to the selected mark’s fill. Both operations restore the opening control’s focus.
- `task test` passed all 10 suites. `task qml-lint` passed.
