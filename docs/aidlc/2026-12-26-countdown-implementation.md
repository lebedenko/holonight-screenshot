# Experimental capture countdown

Status: Implemented

## Inception

Implement the [investigation](2026-11-24-countdown-osd.md) on
`experiment/capture-countdown-osd` from `422dc3f`. Keep the Capture API, settings,
CLI and color picker unchanged. Require explicit approval before merging.

### Acceptance criteria

- [x] After launcher/picker dismissal, show one noninteractive, themed camera badge
  on the confirming output (compositor choice for direct CLI). Check 112×52 minimum,
  20 top margin, stable width, fractional scaling, focus and menu behavior.
- [x] Preserve precise capture timing and target semantics. Skip delays below 500 ms,
  round upward through INT_MAX and skip stale values without displaying zero.
- [x] Fall back invisibly before mapping. Null commit 16 ms early, retain the role
  through acquisition and block uncertain desktop reads. Test failures and cancellation.
- [x] Pass component checks and 100+ decoded comparisons per compositor/backend
  including stress and visible controls. Inspect full Area frames and all destinations.
- [x] Record the user's physical verification of the original badge.
- [x] Outline the badge in the resolved accent with a standalone blue fallback.
  Preserve its outer bounds, rounded corners, content and timing.

## Construction

- [x] [Private layer renderer](../../apps/screenshot/countdown_surface.cpp) and scanner integration. The upstream wlr-protocols XML uses namespace_ for C++ compatibility.
- [x] [Workflow](../../apps/screenshot/workflow.cpp) timing, output selection and [acquisition guard](../../apps/screenshot/countdown.cpp). Skip first mapping with less than 100 ms left to avoid a flash.
- [x] [Fake compositor and timing tests](../../tests/countdown_test.cpp). Keep the original Grim provider for Area layout verification. Drain cancellation commits on private connections. Use a local proxy teardown when layer shell predates v3.
- [x] Integrated compositor checks and [design notes](../capture.md#experimental-countdown).

## Verification and handoff

### Automated checks

The focused capture, countdown and session tests passed. After fixing Area provider
ownership, the countdown suite passed again and `task test` passed all 12 tests.
`task format-check`, `task license-check` and `git diff --check` passed.
Wayland server tests require socket access outside the restricted sandbox.
`task check:integration` passed the pinned container checks, including static
analysis, QML lint, staged installation, all 12 dev tests and all nine tests
using the installed Capture package.

### Integrated desktop checks

Used the [investigation fixtures](2026-11-24-countdown-osd.md) with the app's
own badge. labwc and Sway ran headless with pixman. Hyprland ran nested on
a separate GLES2 labwc. Local logs and decoded comparisons are under ignored
`build/integrated` and `build/matrix`.

For reproduction, launch each harness with an empty environment, a new private
runtime directory, isolated HOME and XDG paths, an explicit private Wayland socket
and verified headless output names. Stop on any setup failure. An earlier mixed
output harness continued after a failed environment import, reached the host
session and was excluded. Its captures and traces were deleted. Use separate
reference frames for each cursor policy and the same explicit grim scale as the
app. At 150% the default grim scale can give an extra pixel of width.

- Tested CLI Screen delays 0, 1, 100, 250, 500, 999, 1000, 1500, 3000, 5000 and
  10000 ms. No countdown role below 500 ms. Three-second traces showed the null
  attach 2985–2986 ms after first attach. Hyprland also repainted the initial
  value on fractional-scale notification. These are client timestamps.
- Screen clipboard and unedited editor Copy matched from CLI and launcher.
  Launcher delays of 3, 5 and 10 seconds and Window clipboard from both entry
  points passed. Early Hyprland references changed outside the badge during
  session startup. Stable retries matched.
- Initial Area confirmation stalled because the overlay received the wrapper
  where it expected Grim. After retaining the original provider, the complete
  frozen desktop and the 250×210 crop at (150,150) matched on all three for CLI
  PNG and launcher clipboard. Traces show hide before mapping.
- Single-output 100%, 125%, 150% and 200% checks matched on each compositor.
  On 1×/1.5× pairs, direct captures showed one badge. Launcher and picker used
  the confirming 1.5× output on labwc and Sway. Disabling it triggered null
  attachment. Nested Hyprland passed a mixed direct capture and an animations-off
  capture in addition to the animations-on series. Its mixed launcher and
  picker both used the confirming 1× Wayland output. Removing the other monitor
  during the delay did not prevent acquisition.
- Widget probes retained a menu and stationary tooltip during display. A click
  through the badge reached the widget and dismissed its tooltip. Focus changes
  during Active Window delay selected the new widget on Sway and Hyprland.
  Closing the confirmed target failed without a PNG on each compositor.
  Early picker runs included missed virtual keys. Selecting a different window
  with the same title also produced a valid capture of the surviving target.
  Unique-title retries confirmed the closure behavior.

### Final repeated comparisons

The final series used the build from `12b395c`. The counts below are exact
decoded RGB matches against a static fixture. Each run also had a live desktop
control with differences spanning the 112×52 badge bounds. Each group of 104
included 52 idle captures without cursor and 52 with cursor and a concurrent
loop of 20 grim grabs. Delays were 500 ms on labwc/Sway and 600 ms on Hyprland.

| Compositor | Screen, grim | Window, native image copy | Active Window, grim -T |
| --- | ---: | ---: | ---: |
| labwc | 104/104 | 104/104 | Unsupported |
| Sway | 104/104 | 104/104 | 104/104 |
| Nested Hyprland | 104/104 | 104/104 | 104/104 |

All 832 matched. Area shares Screen acquisition and was checked separately
before and after cropping. These results apply to the tested fixtures only.
The protocol acknowledgement cannot rule out a compositor snapshot.

### Physical review and visibility follow-up

The user reported that physical verification passed without issues. The original
badge can blend into similar backgrounds, so the user requested an accent outline.
The report covers the pre-outline build and does not specify hardware or compositor
configurations. Keep the experiment separate pending explicit merge approval.

The renderer draws a two-unit inset outline using the window or application
accent. GUI-free captures use the Capture icon's default blue. The countdown
test checks the border pixels and transparent corners. The launcher test checks
live accent changes. Both passed, along with all 12 suites in `task test`,
`task format-check`, QML lint and `git diff --check`. The outlined badge has
not been reviewed on physical hardware.
