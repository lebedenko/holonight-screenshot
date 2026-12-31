# M21 — Incremental canvas rendering

Status: Verified

## Inception

Measure whether local recomposition improves large-capture editing enough to
justify its memory and complexity. Keep the shipping editor, APIs and export
unchanged. Use the [M13 interaction sequence](../performance-v0.2.0.md) and
the [roadmap](../roadmap.md#m21--incremental-canvas-rendering-investigation).

### Acceptance criteria

- [x] Compare the provider, transient patches and 256-pixel tiles in one
  optimized build on private software Sway. Use both layouts and workloads,
  two warmups and ten measured trials in rotating order.
- [x] Report median and p95 input-to-frame, setup, finish, paint and area,
  peak RSS, fallback counts and the 16.7 ms budget per gesture.
- [x] Separately verify pixels, profiles, scaled display, history, cancellation,
  crop, all five vector tools, blur, redaction, drafts, Copy and Save.
- [x] Require 30% median savings per mixed gesture, single-display increases
  within the larger of 10% or 2 ms, and additional median RSS within one
  32-bit image per layout. Require correct output and incremental vector
  gestures in both workloads. Prefer simplicity when results are comparable.
- [x] Publish the commands, results and recommendation. Run focused tests,
  full tests, formatting, links and diff checks. Leave M16 deferred and M22 next.

## Construction

- [x] Build the [isolated editor](../../tests/canvas_probe.py) with the
  [Sway fixture](../../tests/png_sway.sh) and [test-only renderer](../../tests/canvas_probe.h).
- [x] Exercise the editor and compare against the full canvas and export renderers.
- [x] Run the [report](../../tests/canvas_report.py), record the decision and update the roadmap.

The fixture uses tiled windows so the floating editor can submit frames.
An initial mixed pilot exposed a 2× window device pixel ratio. The probe
now divides the requested texture size by the window ratio so the software
surface has one pixel per source pixel. The verification pass reads the
actual backing pixmap and checks its rows and the rendered image profile.
Qt coalesced noncontiguous tile updates and cleared pixels between tiles
in a wide diagonal gesture. The tile prototype now retains a separate
source-size image and copies the affected display rectangle from it.
The [benchmark](../performance-m21.md) includes this memory cost.

## Verification and handoff

The [report](../performance-m21.md) records the environment, exact commands,
per-gesture timing and memory tables. The optimized probe completed 144
timing processes, including 24 warmups. The report script accepted all 120
measured runs. Both prototypes used incremental rendering on every measured
vector gesture. Neither reduced mixed drawing latency by 30%. Retain the
provider. Physical GPU presentation and real mixed-DPI input remain unmeasured.

The initial export check promoted 8-bit pixels to 16-bit before comparing
straight colors. The final check uses the source depth as in the
[PNG tests](../../tests/png_output_test.cpp). The focused
`ctest --test-dir build/dev -R '^(editor|session|png-output)$' --output-on-failure`
passed all three suites in 49.51 seconds with private D-Bus sockets.

The separate verification pass completed all 12 processes. All 1,542 frame
checks and 48 export comparisons passed. Each prototype recorded three
expected fallback frames per verification process and zero in timing runs.

`task test` passed all 12 suites in 78.15 seconds. `task format-check`,
Python syntax checks for the driver and report, 50 local Markdown links
and anchors across the changed documents, and `git diff --check` passed.
The roadmap marks M21 complete, M16 deferred and M22 next. No investigation
checks remain.
