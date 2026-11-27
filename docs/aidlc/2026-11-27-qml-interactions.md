# Fix QML picker, region controls, and editor zoom

Status: Verified

## Inception

Fix three interaction bugs while preserving workflow and document APIs.

### Acceptance criteria

- [x] Return and keypad Enter respect picker focus, ignore auto-repeat, and cannot confirm an empty list.
- [x] Region actions prefer below, then above, then inside, preserving exterior handle clearance and separating the badge where possible.
- [x] Editor zoom steps strictly in the requested direction from the effective scale and disables unavailable steps.

## Construction

- [x] Route both confirmation keys through the [picker shortcut](../../apps/screenshot/Launcher.qml).
- [x] Update action and badge geometry in the [region preview](../../src/capture/RegionPreview.qml) and describe it in the [capture design](../capture.md).
- [x] Bind [editor zoom](../../apps/screenshot/Editor.qml) buttons to the nearest strictly larger and smaller presets.
- [x] Add regression coverage in the [launcher](../../tests/launcher_test.cpp), [region preview](../../tests/region_preview_test.cpp), and [session](../../tests/session_test.cpp) suites.

## Verification and handoff

- `task qml-lint` passed with zero warnings.
- `task test` passed all nine suites with Unix socket access.
- `task test -- -R '^(launcher|session|region|region-preview|editor)$'` passed all five suites with Unix socket access. The added inside-placement badge collision case also passed in a subsequent focused region preview run.
- On an isolated headless Sway compositor with a 640 × 480 output, the 30 × 21 crop moved from (305, 200) to (365, 240). A drag starting 10 pixels below its bottom-center handle extended the crop by 20 pixels. Clicking Capture saved a 30 × 41 PNG. In a separate run, clicking Cancel exited with status 2 and left no output file.
