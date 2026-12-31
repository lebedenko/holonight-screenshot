# M19 — Optional CLI countdown bypass

Status: Verified

## Inception

Allow delayed CLI captures without a badge. Preserve the timer, cursor policy, capture prerequisites and [capture workflow](../capture.md).

### Acceptance criteria

- [x] Help describes the flag. Alone it implies immediate Screen capture to the clipboard. Repetition is harmless. Zero and sub-500 ms delays work. List mode and invalid delays retain their errors.
- [x] Screen produces one valid image after the full delay. Window waits after picker confirmation and opens the editor. Active Window resolves focus at expiry.
- [x] Region freezes at expiry for both aliases. Confirm a crop and verify cancellation exits with status 2.
- [x] Compare saved pixels and Wayland roles on private Sway at 500 and 3000 ms with and without the flag. Check launcher badge, saved preferences and default safeguards.
- [x] Pass focused and full tests, formatting, local Markdown links and diff checks.

## Construction

- [x] Parse the [CLI flag](../../apps/screenshot/main.cpp) and bypass the [countdown wrapper](../../apps/screenshot/workflow.cpp) for all targets, including editor workflows.
- [x] Extend [CLI](../../tests/cli.cmake) and [session](../../tests/session_test.cpp) coverage and update [usage](../USAGE.md) and [design](../capture.md).
- [x] Update the [roadmap](../roadmap.md) after verification.

## Verification and handoff

The sandbox denied private socket creation. With socket access, `task test -- -R '^(cli|capture|countdown|session|launcher|region|region-preview|region-overlay)$'` passed all eight suites. The session tests observed one Screen frame after at least 500 ms with the cursor requested, a valid 3 × 2 PNG, the selected Window in the editor after picker confirmation and the second Active Window after a focus change.

On private headless Sway with pixman at 1280 × 720, the production executable saved four Screen images matching the dimensions and RGBA bytes of a settled Grim reference on a patterned desktop. At 500 and 3000 ms, both runs with the flag waited at least the requested time. `WAYLAND_DEBUG=client` showed one `holonight-screenshot-countdown` role per default run and none with the flag. The flag alone sent the reference PNG to a test `wl-copy` helper. Repeated flags at 0 and 499 ms saved matching pixels without a badge.

Both Region aliases opened the selection layer after 500 ms without a countdown. A virtual pointer drag from (100, 100) to (400, 300) and Enter saved the matching 300 × 200 crop. Escape returned status 2 without a file. A launcher run with a saved 3000 ms delay committed three badge buffers and detached the last before capture.

The patterned desktop initially retained keyboard focus. After explicitly focusing the launcher, a Grim grab during the delay showed the badge. Qt logged unexpected keyboard leave events during the focus change. The launcher exited successfully.

`task test` passed all 12 suites in 79.19 seconds. `task format-check`, local Markdown links and anchors, and `git diff --check` passed. No M19 checks remain. M20 is next and M16 remains deferred.
