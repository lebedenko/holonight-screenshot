# M13 — Performance baseline

Status: Verified

## Inception

Compare d384ffd with M10–M12 without shipping instrumentation or optimizations.

### Acceptance criteria

- [x] Measure two warmups and ten samples per layout and workflow, verify pixels and rank costs.

## Construction

- [x] Reuse headless Sway fixtures and instrument isolated RelWithDebInfo copies.

## Verification and handoff

See the [performance report](../performance-v0.2.0.md) for the two layouts, CPU and memory probes, ranked backlog, timing and decoded checks. Both builds used isolated source copies in build/rc. Synchronized comparisons and frame-paced replay found no confirmed editor regression. Direct grim reproduced the transient post-launcher strip on the baseline and resolved after repaint. Physical hardware latency remains outstanding.
