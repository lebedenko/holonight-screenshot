# Color Picker feedback and integer RGB

Status: Verified

## Inception

Confirm successful standalone copies and make the shared PickColor preview easier
to read. Preserve the portal API, sampling, color management, preview geometry,
editor eyedropper behavior and CLI options.

### Acceptance criteria

- [x] Desktop and CLI copy uppercase `#RRGGBB` without a newline. Only success
  requests one low urgency, silent, transient notification with the picker name,
  icon, copied value and 1500 ms duration. Preserve cancellation and errors.
- [x] Missing, rejecting and stalled services preserve success with a 1000 ms call timeout.
- [x] Hex and decimal RGB use identical rounded bytes for black, white, mixed and
  boundary samples. Keep the card on screen near edges.
- [x] Assess notification overlap during rapid repeated sampling.

## Construction

- [x] Add best-effort delivery in [Color Picker](../../apps/color-picker/main.cpp)
  and extend [private bus tests](../../tests/color_picker_test.cpp).
- [x] Share channel rounding in [RegionPreview](../../src/capture/RegionPreview.qml)
  and extend [preview tests](../../tests/region_preview_test.cpp).
- [x] Update user documentation and roadmap.

## Verification and handoff

- Focused `color-picker` and `region-preview` passed. The private bus needed
  socket access outside the sandbox. The tests caught Qt promoting urgency to
  an integer. Explicit byte wrapping fixed the wire type. Normal and early
  replies, cancellation, invalid results, portal loss, clipboard failure,
  missing service, rejection and timeout passed. Desktop and CLI use the same
  executable and success path.
- The component QML tests verified matching labels for all four samples and
  placement at the top left and bottom right.
- `task test` passed all 12 suites. `task qml-lint`, `task format-check` and
  `git diff --check` passed.

### Rapid sampling

Ran the built client three times per trial in headless Sway with a private
bus, installed HoloNight shell and portal, virtual pointer and real wl-copy.
Relaunching after about 180 ms froze the previous notification into the next
preview. Three unobstructed picks copied `#131A24`. In a second trial, picking
inside the notification after another 1.6 seconds copied its background
`#1E2836`. The third pick away from it again copied `#131A24`. Wait for the
notification to clear before launching if it covers the target.

During the original trials the installed portal still embedded the fractional
preview. The component tests verified the new labels. Notification duration, sound
and history depend on the daemon.

## Notification layout follow-up (2026-12-27)

Status: Verified

The user reported that manual checks passed and requested a separate title
and body because the entire confirmation appeared in the title.

- [x] Use `HoloNight Color Picker` as the title and `Copied #RRGGBB to clipboard.`
  as the body. Preserve delivery behavior and clipboard content.
- [x] Verify both fields on the private bus and inspect the rendered notification.

The focused `color-picker` test passed. In headless Sway, HoloNight Shell
showed the app name in bold with `Copied #131A24 to clipboard.` beneath it.
The installed portal now showed `#131A24` and `RGB 19, 26, 36` together.
After the serial run was terminated, `task test -- -j 4` passed all 12 suites.
`task format-check` and `git diff --check` passed.
