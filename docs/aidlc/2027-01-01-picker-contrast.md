# Window picker selection contrast

Status: Verified

## Inception

The [M16 reproduction](2027-01-01-m16-wayland.md) showed #081018 text on #122137 after searching at 150% scale. Fix both labels in the [shared picker](../capture.md#session-capabilities-and-window-capture) for launcher and CLI.

### Acceptance criteria

- [x] Both labels reach 4.5:1 on the opaque window surface tinted with 14% accent at rest, 20% on hover and 24% on press. Respect accent alpha and live palette changes.
- [x] Moving selection restores normal colors. Keyboard focus stays distinct and long titles elide at minimum size.
- [x] Confirm the rendered result at 150% in HoloNight and run standalone Qt checks.

## Construction

- [x] Bind the [delegate](../../apps/screenshot/WindowPicker.qml) to public Qt palette roles and the painted fill.
- [x] Extend [launcher coverage](../../tests/launcher_test.cpp) and update the [design](../capture.md) and [M7 roadmap](../roadmap.md#m7--window-picker-search-and-selection).

## Verification and handoff

- Basic and Fusion each passed 14 focused launcher checks and 11 focused session checks including setup and cleanup. The launcher test waited for asynchronous palette updates and checked both labels, the public background, two-row navigation and minimum-size elision. The session cases exercised launcher and CLI capture. Fusion covered standalone styling because Breeze was unavailable.
- Native HoloNight dark with blue accent on Labwc at 150% reproduced the M16 query `m16landmarks`. Both labels changed from #081018 to #E7EDF5 against #122137, raising contrast from 1.18:1 to 13.73:1. Down added the focus ring. The same text reached 12.69:1 on hover (#152744) and 11.88:1 on press (#172C4C). No QML property errors appeared. Local captures are in `build/m16/picker-17s7t60z` and `build/m16/picker-bkwsfb3g`.
- `task qml-lint` passed with zero warnings. `task test` passed all 12 CTest targets. Markdown validation found no broken local links. `git diff --check` passed.

M16 remains open for two-display testing.
