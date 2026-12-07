# Frozen overlay coverage recovery

Status: Verified

## Inception

A brief exposure or logical size mismatch discards an active frozen selection. Keep the initial readiness deadline and allow active selections to recover. See the [capture design](../capture.md#frozen-region-selection).

### Acceptance criteria

- Preserve the frozen frame and drag through up to 500 ms of incomplete coverage, with a fixed deadline for each loss.
- Defer a pending confirmation until coverage returns and verify layout before delivering a crop or color.
- Report affected outputs and coverage conditions on expiry. Keep immediate failures for layout changes, closure, hiding, protocol loss and rendering errors.
- Provide an opt-in coverage trace and verify with an offscreen regression and labwc scenarios.

## Construction

- [x] Implement coverage recovery and confirmation in [RegionOverlay](../../src/capture/region_overlay.cpp).
- [x] Add the [offscreen regression](../../tests/region_overlay_test.cpp) and document diagnostics.

## Verification and handoff

- `task test -- -R '^region-overlay$'` passed. The offscreen test verified release and confirmation during recovery, expiry despite repeated resize events, and a verified layout change during recovery.
- `task test` passed all 10 targets with local socket access. The sandboxed run could not connect to the Wayland test sockets used by the session tests.
- `git diff --check` and a clang-format dry run passed.
- A verbose focused run with the documented logging rule emitted loss, recovery, and expiry entries with sizes and drag and confirmation state.
- Nested labwc on Xvfb produced a 200 × 200 PNG from a three-second Region capture. Moving the second nested output during selection caused exit status 1 with an output-layout diagnostic and no PNG.
- A second three-second Region capture used labwc’s virtual pointer to drag from (900, 200) to (1150, 400) across the seam at x = 1024. It produced the expected 250 × 200 PNG.
