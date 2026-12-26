# Experimental capture countdown

Status: In progress

## Inception

Implement the [investigation](2026-11-24-countdown-osd.md) on
`experiment/capture-countdown-osd` from `422dc3f`. Keep the Capture API, settings,
CLI and color picker unchanged. Require explicit approval before merging.

### Acceptance criteria

- [ ] After launcher/picker dismissal, show one noninteractive, themed camera badge
  on the confirming output (compositor choice for direct CLI). Check 112×52 minimum,
  20 top margin, stable width, fractional scaling, focus and menu behavior.
- [ ] Preserve precise capture timing and target semantics. Skip delays below 500 ms,
  round upward through INT_MAX and skip stale values without displaying zero.
- [ ] Fall back invisibly before mapping. Null commit 16 ms early, retain the role
  through acquisition and block uncertain desktop reads. Test failures and cancellation.
- [ ] Pass component checks and 100+ decoded comparisons per compositor/backend
  including stress and visible controls. Inspect full Area frames and all destinations.
- [ ] Document physical review, including GPU, cursor, animations, mixed outputs
  and user acceptance of appearance before release.

## Construction

- [x] [Private layer renderer](../../apps/screenshot/countdown_surface.cpp) and scanner integration. The upstream wlr-protocols XML uses namespace_ for C++ compatibility.
- [x] [Workflow](../../apps/screenshot/workflow.cpp) timing, output selection and [acquisition guard](../../apps/screenshot/countdown.cpp). Skip first mapping with less than 100 ms left to avoid a flash.
- [x] [Fake compositor and timing tests](../../tests/countdown_test.cpp). Keep the original Grim provider for Area layout verification. Drain cancellation commits on private connections. Use a local proxy teardown when layer shell predates v3.
- [ ] Integrated compositor checks and handoff.

## Verification and handoff

Pending automated, live and physical checks.
