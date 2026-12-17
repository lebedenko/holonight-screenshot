# Stabilize region overlay confirmation tests

Status: Verified

## Inception

Determine whether layout verification can finish during simulated keyboard input.
Limit changes to test synchronization. Leave any production fix for separate review.

### Acceptance criteria

- [x] In all seven scenarios the primary and editor controls stay disabled while confirmation is pending and repeated keys cannot replace the action.
- [x] Each row emits one selection with the expected action and crop after verification.
- [x] Repeat region-overlay in dev and isolated TSan builds with existing failure criteria and timeouts. Pass all 11 tests with `task test`.

## Construction

- [x] Trace keyboard confirmation through [RegionOverlay](../../src/capture/region_overlay.cpp).
- [x] Control verification completion in the [overlay fixture](../../tests/region_overlay_test.cpp).

## Verification and handoff

Before the change, the [isolated TSan build](2026-12-17-tsan-runtime.md)
reproduced the failure with `region-overlay-test selectionActions:shift-keypad-enter -vs`.
The trace showed `layoutVerified` and one `selected(OpenEditor)` before the
zero-selection assertion at the original line 153. QtTest processes events
between key presses and releases. A fast successful check can therefore
retire the view and emit the expected selection during key delivery.
This explains the test timing failure. No production defect was confirmed.

The test stops periodic polling and drains any active poll before creating
a temporary marker. The fake hyprctl waits for marker removal, so the test
controls completion through the disabled-state and duplicate-input checks.
A signal spy checks for exactly one verification after release.

- `ctest --preset dev -R '^region-overlay$' --repeat until-fail:5 -V` passed
  five times, including all 35 selection cases across the runs.
- The isolated shift-keypad-enter row passed its Qt assertions in three
  consecutive runs. Each process exited 66 with sanitizer reports.
- The installed TSan runtime also hit the previously documented thread
  registry check after the first row. No sanitizer settings or timeouts changed.
- `clang-format --dry-run --Werror tests/region_overlay_test.cpp` and
  `git diff --check` passed.
- Three runs of
  `python3 scripts/run-tsan.py --test-dir "$PWD/build/runtime-check/app" -R '^region-overlay$' -V`
  each passed all 12 QtTest checks including the seven selection rows.
  Each runner exited 8 with sanitizer reports including Qt thread pool
  and binding data races. These findings remain open for separate review.
- Sandboxed `task test` failed session and color-picker on local socket
  setup. The approved run outside the sandbox passed all 11 tests.
