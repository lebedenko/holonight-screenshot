# Screenshot 0.2.0 performance baseline

## Scope and method

Compare `d384ffd` with the editor sources at `3ef82e3`. Both used identical
RelWithDebInfo flags (`-O2 -g -DNDEBUG`), Qt 6.12.1, software Qt Quick, headless
Sway with pixman and the same seeded RGB noise fixture. The host exposed 16
logical CPUs (i9-9900K) and 31 GiB RAM. The [previous workload](aidlc/2026-12-14-wayland-performance-profile.md)
used different hardware. Compare revisions within this run only.

- Single output used 3840 × 2160 at 1×. Mixed used 1920 × 1080 at 1× beside
  3840 × 2160 at 2×, yielding a 7680 × 2160 desktop.
- Each layout and revision had private sockets, clipboard, configuration and
  fresh per-process state. Run two warmups then ten measured repetitions each
  for launcher, Area, editor Copy and editor Save. The Area rectangle ran from
  (1700, 180) to (2200, 480). Save used an explicit path.
- Monotonic time starts before spawning for startup and capture. Screen ends
  at delivery to the workflow. Launcher, editor and Area end at the first
  Qt frame submission (last output for Area). These include process startup.
  Interaction timing starts at Qt Test injection or the document operation
  and ends at the next frame submission. These are software submissions,
  excluding physical display latency.
- Use thread CPU clocks around document rendering and PNG writing, elapsed
  time from shortcut injection to export completion, and process peak RSS
  from getrusage. The editor sequence zooms in from Fit to allow a 20-pixel
  pan, draws a rectangle in five steps, moves, resizes, changes width, opens
  the color popover and adds 40 width edits to history. A second zoom is
  scheduled 60 ms after dispatch to check responsiveness during export.
  Raw logs, fixtures, instrumented copies and probes stay under ignored
  `build/rc/`. No optimization ships with this report.

## Interpretation

Host compiler and analysis jobs overlapped the cohorts. Even PNG encoding,
whose implementation and decoded input were unchanged, varied substantially.
The first table records observed load, including contention. Use synchronized
runs and targeted probes to assess possible regressions.

### Independent workflows

Median milliseconds after warmup, except memory in MiB. Each cell shows
baseline → candidate. UI and memory rows use the Copy workflow unless noted.

| Measurement | Single | Mixed |
| --- | ---: | ---: |
| Launcher | 200 → 298 | 224 → 423 |
| Screen ready | 797 → 1103 | 2944 → 4912 |
| Area ready | 894 → 1113 | 3213 → 5675 |
| Editor | 1103 → 1473 | 3302 → 5346 |
| Copy | 1600 → 2857 | 3641 → 5457 |
| Copy encoding, elapsed | 1582 → 2798 | 3606 → 5398 |
| Copy encoding, CPU | 1576 → 2482 | 3590 → 4761 |
| Save | 1732 → 2410 | 4587 → 6156 |
| Save encoding, elapsed | 1699 → 2376 | 4535 → 6084 |
| Save encoding, CPU | 1687 → 2193 | 4362 → 5203 |
| Copy shortcut return | 8.8 → 31.7 | 14.5 → 14.2 |
| Save shortcut return | 8.4 → 18.2 | 17.5 → 25.9 |
| Zoom frame during encoding | 5.7 → 19.8 | 3.9 → 4.9 |
| Recomposition, elapsed | 5.8 → 10.7 | 11.4 → 12.1 |
| Recomposition, CPU | 5.8 → 6.8 | 9.0 → 9.6 |
| RSS at capture | 195 → 195 | 356 → 357 |
| RSS after initial edits | 340 → 340 | 386 → 377 |
| RSS after 40 further edits | 340 → 340 | 386 → 378 |
| RSS after Copy | 385 → 385 | 423 → 424 |
| RSS after Save | 340 → 341 | 386 → 376 |

Each process contributed its median substantial render (over 1 ms), typically
59 renders. RSS is a high-water mark. The small history increment cannot rule
out retained memory. A separate fractional-scale 1920 × 1080 run with automatic
close disabled completed two consecutive Saves in 244 and 229 ms with the same
193.6 MiB high-water mark.

## Correctness

All included primary repetitions matched direct `grim -g` at 500 × 300 or
1000 × 600. Decoded Copy and Save RGB pixels matched at both desktop sizes.
The same selected rectangle ended at (1740, 820) with size 140 × 70 in all
96 editor processes. Comparing mixed Area to a full-desktop subimage instead
of direct region capture revealed a one-column resampling difference at the seam.

An immediate capture after the tiled launcher exited occasionally saw black
pixels from desktop x=1920 onward. A separate baseline-only reproduction used
direct grim without Screenshot's Area code. Four of twelve immediate frames
showed the same strip. All twelve matched after 500 ms of compositor settling.
The affected single-output primary iteration was replaced in a fresh session.
Allow the fixture to repaint between workflows in future runs.

## Paired checks

To reduce the effect of varying load, start each revision's launcher, Area
and Copy workflows together at a barrier in separate Sway sessions. Retain
the same two warmups and ten repetitions. All 48 Copy images including
warmups matched the saved references. One additional single-output Area
sample showed the same transient desktop strip described above.

| Median ms | Single | Mixed |
| --- | ---: | ---: |
| Launcher | 519 → 644 | 366 → 366 |
| Area | 2899 → 2880 | 5302 → 5518 |
| Screen | 2695 → 2327 | 4140 → 4220 |
| Editor | 3566 → 3517 | 4516 → 4669 |
| Copy | 5052 → 4793 | 4589 → 4689 |
| Copy encoding, CPU | 2579 → 2559 | 4222 → 4195 |

The large independent Copy gap disappeared under matched load. The
single-output launcher difference did not reproduce in a separate
alternating-order run on one compositor (two warmups and ten measured
starts per revision, 476 → 462 ms). There is no confirmed regression from
M10–M12. Shared-host variation limits the precision of smaller differences.
Mixed
capture readiness costs include the larger raster and an extra output.
These two layouts cannot isolate scaling alone.

### Canvas and inspector

Some fixed-rate steps merged under load. For the interaction comparison,
replay each sequence inside the editor, wait for each frame before advancing
and undo back to the original image between trials. Discard two warmups and
take ten medians per layout and revision. Each drawing trial contains five
motion submissions. No rendering or encoding code changed.

| Median ms | Single | Mixed |
| --- | ---: | ---: |
| Zoom | 3.79 → 3.85 | 6.35 → 4.59 |
| Middle drag | 1.72 → 2.15 | 1.64 → 1.64 |
| Draw | 11.13 → 11.95 | 49.78 → 51.57 |
| Move | 10.95 → 11.98 | 45.43 → 40.65 |
| Resize | 11.61 → 12.10 | 43.36 → 37.99 |
| Change width | 12.72 → 11.95 | 42.55 → 45.66 |
| Open color popover | 4.69 → 4.95 | 14.19 → 12.78 |

A separate 1.25× diagnostic at 1920 × 1080 alternated the normal color
popover and an instrumented build with its checkerboard Repeater models
set to zero. After two warmups the ten opening medians were 20.1 and
17.1 ms, with 3.4 ms median paired savings. This measures the combined
delegate, layout and paint cost. It does not separate construction from
rasterization. The empty variant is only a diagnostic.

## Priorities for subsequent work

1. **PNG encoding (medium effort).** Encoding consumed more than 97% of
   median Copy and Save latency in both layouts. The GUI still submitted
   frames during encoding. Benchmark faster lossless settings on photos,
   flat UI and noise, accounting for file size, clipboard lifetime, alpha
   and color profiles. Retain snapshot isolation.
2. **Mixed desktop acquisition (medium to large).** Users wait several
   seconds before interacting. Time grim acquisition, transport, decoding
   and scaling separately before changing transport. Retain cross-output
   pixel checks and a compositor repaint barrier.
3. **Full-image redraw (large).** Mixed drawing misses a 16.7 ms frame
   budget. The image provider requests a full render per revision and
   the renderer detaches the image to paint marks. Prototype a transient
   gesture layer or dirty-region updates. Verify redactions, crops,
   annotation edges, undo and final export against the full renderer.
4. **Checkerboard (small).** A single tiled background could recover a
   few milliseconds on opening. Preserve transparent samples and fractional
   edges. Prioritize below capture and continuous drag work.

The repeated-edit and export checks give no evidence of unbounded growth
in this short sequence. They cannot establish long-session memory behavior.
Physical GPU presentation and real mixed-DPI input remain unmeasured.
