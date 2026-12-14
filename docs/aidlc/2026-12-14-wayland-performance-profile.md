# HoloNight Screenshot Wayland performance profile

Status: Verified

## Inception

Measure launcher startup, region readiness, editor interaction, and PNG export
on private headless Wayland sessions with a fixed textured desktop.

### Acceptance criteria

- [x] Identify the tested commit and build with RelWithDebInfo.
- [x] Rehearse both layouts, then collect two warmups and ten fresh-process
  samples per workflow and layout. Record timings and application peak RSS.
- [x] Verify the cross-output crop and decoded Copy/Save equality.
- [x] Record environment, findings, and blocked checks. Track physical
  mixed-scale labwc acceptance in the Wayland validation record.

## Construction

- [x] Reused the virtual pointer and keyboard client from the local action
  acceptance harness. Kept all profiling code, traces, and images under
  ignored `build/` directories.
- [x] Run separate perf recordings of region capture, rectangle drag, and export.
- [x] Apply faster lossless compression to the temporary desktop capture stream, then rerun both layouts.

## Verification and handoff

The baseline application source was
`329c574eef714fb2d7060651dff66cf3e421b48c`, which closes the
[local quality baseline](2026-12-14-release-quality-baseline.md).
The ordinary release preset built successfully with
`cmake --preset release -B build/profile -DCMAKE_BUILD_TYPE=RelWithDebInfo`
and `cmake --build build/profile`. Timed runs used the same configuration
in `build/profile/probed` with an isolated source copy. The profiling
build recorded `CLOCK_MONOTONIC` timestamps and application `VmHWM`
from `/proc/self/status`.

### Environment and workload

| Item | Configuration |
| --- | --- |
| Host | Intel Core i9-14900HX, 32 logical CPUs, 62 GiB RAM, x86-64 Linux 7.3.8-arch1-1, GCC 16.2.1, CMake 4.5.1 |
| Renderer | Headless Sway 1.12 with pixman 0.46.4, Qt 6.12.1 Wayland QPA and Qt Quick software scene graph |
| Capture and inspection | grim 1.5.0, wl-clipboard 2.3.0, wlr-randr 0.5.0, imv 5.0.1, Pillow 13.0.0, perf 7.3.8-1 |
| Single output | HEADLESS-1 at (0, 0), 3840 × 2160 at 1× |
| Mixed scale | HEADLESS-1 at (0, 0), 1920 × 1080 at 1×. HEADLESS-2 at (1920, 0), 3840 × 2160 at 2×. Full desktop capture was 7680 × 2160. |
| Fixture | Seeded textured images displayed by imv. Each layout had its own Sway session, socket, scene, and clipboard. Each app process started with its own state directory. |
| Inputs | Zero-delay region selection (1700, 180) to (2200, 480), full-desktop editor capture, Ctrl+- to zoom out, five paced rectangle drag steps, and Ctrl+C or Ctrl+S. Save used a predetermined output path. |

Launcher timing starts immediately before spawning the process. Region timing
starts when the zero-delay capture request enters the workflow. For each
editor action, input timing starts at injection and uses the first
`QQuickWindow::afterFrameEnd` emission after the corresponding handler.
Export timing begins at the shortcut handler entry and ends when the PNG
write or clipboard helper returns successfully. Frame numbers describe Qt
submissions in headless Sway. RSS is the app's high-water mark for the entire
process, including capture and any export in that repetition.

### Results

Both layouts passed a rehearsal before measurement. Each table row contains
ten measured repetitions after two warmups. Drag rows summarize the median
of five motion-to-frame measurements per process. The all-steps row includes
each motion. Region readiness uses the later of the two output submissions
on mixed scale.

The baseline JSONL, output geometry, and probe logs are in
`build/profile-data/baseline-single-uyrnm3jz` and
`build/profile-data/baseline-mixed-01dduitm`.
| Layout | Workflow | Time in ms, median (range) | App peak RSS in MiB, median (range) |
| --- | --- | ---: | ---: |
| Single | Launcher | 201.0 (169.9–232.7) | 111.1 (111.0–111.2) |
| Single | Region, all outputs | 1722.8 (1637.5–1778.4) | 274.5 (273.8–274.9) |
| Single | Region, HEADLESS-1 | 1722.8 (1637.5–1778.4) | Same process |
| Single | Editor zoom | 5.3 (4.4–5.7) | 167.9 (167.6–173.5) |
| Single | Editor rectangle drag | 11.1 (10.6–11.5) | 237.1 (231.9–237.5) |
| Single | Editor Copy | 1687.9 (1672.5–1784.3) | 249.6 (245.1–251.3) |
| Single | Editor Save | 1696.4 (1660.6–1774.4) | 237.5 (232.0–237.8) |
| Single | Rectangle drag, all 50 steps | 11.1 (6.5–18.4) | Same process |
| Single | Copy, encode phase | 1680.9 (1665.9–1777.9) | Same process |
| Single | Copy, helper phase | 6.5 (5.8–7.0) | Same process |
| Mixed | Launcher | 195.7 (167.5–234.6) | 111.1 (110.6–111.7) |
| Mixed | Region, all outputs | 3908.0 (3780.4–4068.4) | 344.2 (308.4–349.1) |
| Mixed | Region, HEADLESS-1 | 3864.1 (3737.3–4024.2) | Same process |
| Mixed | Region, HEADLESS-2 | 3908.0 (3780.4–4068.4) | Same process |
| Mixed | Editor zoom | 4.5 (3.9–4.9) | 262.7 (262.3–268.1) |
| Mixed | Editor rectangle drag | 21.7 (19.1–24.5) | 329.9 (324.1–331.1) |
| Mixed | Editor Copy | 3429.4 (3365.8–3589.4) | 355.1 (349.4–357.0) |
| Mixed | Editor Save | 3443.6 (3381.7–3686.2) | 324.3 (324.0–330.3) |
| Mixed | Rectangle drag, all 50 steps | 21.4 (16.0–26.2) | Same process |
| Mixed | Copy, encode phase | 3419.9 (3353.7–3580.0) | Same process |
| Mixed | Copy, helper phase | 10.0 (8.3–12.6) | Same process |

<details>
<summary>Individual measured repetitions in run order</summary>

| Layout | Workflow | Time (ms) | App peak RSS (MiB) |
| --- | --- | --- | --- |
| Single | Launcher | 201.5, 200.5, 179.8, 232.7, 169.9, 199.8, 201.5, 192.8, 210.7, 207.8 | 111.0, 111.0, 111.1, 111.0, 111.1, 111.0, 111.2, 111.2, 111.2, 111.0 |
| Single | Region, all outputs | 1746.9, 1735.5, 1705.8, 1778.4, 1721.1, 1724.5, 1637.5, 1746.7, 1709.6, 1658.5 | 273.8, 274.8, 274.5, 274.9, 274.9, 274.0, 274.0, 274.3, 274.6, 274.6 |
| Single | HEADLESS-1 | 1746.9, 1735.5, 1705.8, 1778.4, 1721.1, 1724.5, 1637.5, 1746.7, 1709.6, 1658.5 | Same process |
| Single | Editor zoom | 5.2, 5.7, 5.3, 4.4, 5.3, 5.6, 4.5, 4.9, 5.5, 5.5 | 167.6, 167.9, 167.9, 167.7, 167.6, 173.3, 173.4, 173.5, 173.2, 167.9 |
| Single | Editor rectangle drag | 10.9, 11.1, 11.5, 10.7, 11.4, 10.6, 11.0, 11.3, 11.3, 11.0 | 237.2, 237.1, 231.9, 237.1, 237.4, 231.9, 237.5, 237.2, 232.0, 237.1 |
| Single | Editor Copy | 1684.2, 1784.3, 1681.9, 1672.5, 1698.7, 1697.9, 1678.0, 1691.6, 1674.2, 1776.7 | 251.3, 249.6, 249.5, 250.3, 250.4, 249.3, 249.6, 249.7, 245.1, 250.2 |
| Single | Editor Save | 1686.7, 1685.4, 1774.4, 1684.6, 1703.3, 1702.0, 1660.6, 1690.9, 1725.1, 1741.2 | 232.0, 237.3, 237.7, 237.8, 237.7, 232.1, 237.4, 237.6, 237.7, 232.0 |
| Mixed | Launcher | 193.2, 167.5, 234.6, 226.0, 174.6, 205.9, 202.0, 198.3, 168.2, 167.9 | 111.1, 111.2, 111.7, 111.4, 111.1, 110.6, 111.1, 110.7, 111.5, 111.5 |
| Mixed | Region, all outputs | 4068.4, 3960.8, 3924.6, 3866.9, 3780.4, 3876.4, 3867.2, 3907.7, 3920.0, 3908.4 | 349.1, 349.1, 349.0, 340.8, 308.9, 308.5, 349.1, 308.6, 308.4, 347.6 |
| Mixed | HEADLESS-1 | 4024.2, 3911.4, 3874.7, 3840.4, 3737.3, 3831.6, 3822.4, 3868.9, 3862.5, 3865.6 | Same process |
| Mixed | HEADLESS-2 | 4068.4, 3960.8, 3924.6, 3866.9, 3780.4, 3876.4, 3867.2, 3907.7, 3920.0, 3908.4 | Same process |
| Mixed | Editor zoom | 4.6, 4.0, 4.7, 4.6, 4.3, 4.6, 4.0, 4.4, 4.9, 3.9 | 268.1, 262.7, 262.7, 262.6, 262.8, 268.1, 262.3, 268.1, 267.9, 262.3 |
| Mixed | Editor rectangle drag | 19.1, 24.4, 21.2, 22.9, 20.6, 21.5, 22.0, 22.8, 24.5, 20.0 | 330.0, 324.1, 329.3, 330.2, 328.1, 330.1, 331.1, 330.5, 325.3, 329.9 |
| Mixed | Editor Copy | 3370.9, 3420.9, 3410.3, 3437.8, 3365.8, 3373.1, 3454.6, 3546.9, 3589.4, 3445.2 | 351.7, 357.0, 351.0, 349.4, 354.6, 349.4, 356.5, 356.7, 355.9, 355.6 |
| Mixed | Editor Save | 3450.7, 3686.2, 3434.6, 3381.7, 3459.8, 3395.3, 3477.1, 3436.5, 3558.4, 3433.1 | 330.3, 330.1, 324.2, 324.1, 330.0, 324.2, 324.1, 328.8, 324.0, 324.4 |

</details>

### Correctness

The region crop matched direct `grim -g` at 500 × 300 on one output
and 1000 × 600 across the mixed-scale seam. Pasting after the editor
exited produced the same decoded image as Save, at 3840 × 2160 and
7680 × 2160, respectively. Baseline rehearsals were compared channel
by channel, including alpha. Each baseline timing repetition also
checked dimensions and the decoded RGB hashes.

### Capture adjustment

The single-output perf recording placed the three hottest leaf functions
in grim's libz deflate path. The desktop provider now requests PNG level 1
for the temporary capture stream. The application still decodes the stream
before producing the overlay or editor image. Final clipboard and file
encoding use the shared Qt PNG encoder. The existing Grim fixture covers
argument handling with the cursor enabled and disabled.

The verification reruns the same workload and checks the crop and
Copy/Save across all four decoded channels.

### Diagnostics

Separate runs used `perf record -F 197 -e cpu-clock:u --user-callchains
--call-graph dwarf,8192`. The first invocation without
`--user-callchains` was denied by the host perf policy. The restricted
user-space recordings completed without a host configuration change.

- Region readiness took longer on the 16.6 megapixel mixed-scale canvas.
  In the region diagnostic, grim's libz work accounted for 64.7% of
  user-space CPU samples on one output and 69.9% on mixed scale. The hottest
  stacks reached `deflate` through `png_write_row`.
- Median export was 1.69–1.70 s on one output and 3.43–3.44 s on mixed scale.
  In the mixed-scale Copy and Save traces, libpng and zlib were prominent on
  the app thread. The timing probe put the median Copy render-and-encode
  phase at 3.42 s and the helper at 10.0 ms. Defer the larger export
  responsiveness change until after 0.1.0. [Editor export follow-up](2026-12-14-editor-export-responsiveness.md)
- The mixed-scale rectangle drag showed a 21.7 ms median per repetition
  compared with 11.1 ms on one output. In the editor, the image provider
  recomposes the canvas on document revisions. The larger canvas raises
  both interaction time and the process high-water mark. The reported
  high-water marks show per-process peaks across fresh launches. They
  cannot establish whether repeated edits in a long-lived editor retain
  memory.

Full recordings are under `build/profile-data/perf-single-i0m_8fx_`,
`perf-mixed-zlt7x864`, `perf-drag-single-i95qguqj`, and
`perf-drag-mixed-nb86izus`.

### Post-fix verification

The focused `task test -- -R '^grim$'` and the full `task test` passed.
The full run passed all ten CTest entries. `task format-check`,
`task license-check`, `bash -n scripts/ci/integration.sh`, and
`git diff --check` passed. The standard RelWithDebInfo build was rebuilt
successfully. The rerun uses the same probes from
`build/profile/probed-fast` and the desktop compression change saved in
`build/profile-data/tested-fix.patch`.

The first post-fix cohort stopped after four complete single-output
repetitions. The harness tried to close the launcher before Sway listed
its submitted window. The retry waits for the compositor window after
recording the first-frame timestamp. A fresh cohort excludes the partial
run in `build/profile-data/fast-grim-baseline-single-s2ishxxr`.

The command session terminated the mixed-scale cohort after seven
complete measured repetitions. The resumed isolated session repeated
both warmups, discarded the incomplete eighth repetition, and started
measurement again at repetition eight.

Median region readiness fell from 1722.8 ms to 455.6 ms on one output
(74% lower) and from 3908.0 ms to 1145.1 ms on mixed scale (71% lower).
Median region peak RSS changed by less than 1 MiB on either layout. All 12 post-fix runs of each export and crop
workflow, including warmups, matched the corresponding baseline
rehearsal's RGBA hash exactly. The authored rectangle and output dimensions
were preserved.

Launcher timings also shifted between cohorts, even though the launcher
workload does not run grim. Treat that shift and smaller editor timing
changes as session differences. An independent same-session comparison
alternated levels 6 and 1 with three direct grim captures per level.
The capture stream decoded identically for every run.

| Layout | Level 6 median | Level 1 median | Temporary PNG size |
| --- | ---: | ---: | --- |
| Single | 1360.9 ms | 282.7 ms | 9,676,803 → 10,222,841 bytes |
| Mixed | 3384.2 ms | 794.1 ms | 25,386,211 → 25,664,056 bytes |

The capture stream comparison is under
`build/profile-data/transport-single-pqskkt38` and
`build/profile-data/transport-mixed-ord7q78h`. Post-fix timing data is under
`build/profile-data/fast-grim-baseline-single-sflzqou2`,
`build/profile-data/fast-grim-baseline-mixed-14cpzef4`, and
`build/profile-data/fast-grim-resumed-baseline-mixed-jdlamdbi`.
The merged mixed-scale sample list is in `build/profile-data/fast-grim-mixed-complete`.

| Layout | Workflow | Time in ms, median (range) | App peak RSS in MiB, median (range) |
| --- | --- | ---: | ---: |
| Single | Launcher | 96.2 (90.0–113.9) | 111.6 (111.2–112.3) |
| Single | Region, all outputs | 455.6 (438.4–480.1) | 274.8 (273.7–275.2) |
| Single | Region, HEADLESS-1 | 455.6 (438.4–480.1) | Same process |
| Single | Editor zoom | 5.1 (2.4–5.5) | 173.2 (162.5–173.6) |
| Single | Editor rectangle drag | 10.0 (6.2–10.8) | 237.3 (231.7–237.8) |
| Single | Editor Copy | 1600.1 (1592.7–1742.8) | 249.7 (244.1–251.0) |
| Single | Editor Save | 1628.6 (1595.8–1683.0) | 237.7 (232.0–238.1) |
| Single | Rectangle drag, all 50 steps | 10.0 (4.9–15.5) | Same process |
| Single | Copy, encode phase | 1594.7 (1587.1–1738.0) | Same process |
| Single | Copy, helper phase | 5.5 (4.8–5.9) | Same process |
| Mixed | Launcher | 106.2 (94.6–112.3) | 111.1 (110.7–111.6) |
| Mixed | Region, all outputs | 1145.1 (1117.0–1184.9) | 345.0 (309.4–349.4) |
| Mixed | Region, HEADLESS-1 | 1117.9 (1088.7–1155.8) | Same process |
| Mixed | Region, HEADLESS-2 | 1145.1 (1117.0–1184.9) | Same process |
| Mixed | Editor zoom | 4.1 (3.1–5.2) | 268.3 (262.8–268.4) |
| Mixed | Editor rectangle drag | 17.5 (14.0–19.3) | 330.1 (324.0–331.2) |
| Mixed | Editor Copy | 3337.9 (3280.7–3398.1) | 356.6 (350.2–358.1) |
| Mixed | Editor Save | 3382.4 (3285.0–3441.6) | 329.6 (324.5–331.6) |
| Mixed | Rectangle drag, all 50 steps | 17.7 (9.2–21.5) | Same process |
| Mixed | Copy, encode phase | 3328.7 (3271.0–3389.1) | Same process |
| Mixed | Copy, helper phase | 9.5 (8.1–10.1) | Same process |

<details>
<summary>Individual measured repetitions in run order</summary>

| Layout | Workflow | Time (ms) | App peak RSS (MiB) |
| --- | --- | --- | --- |
| Single | Launcher | 98.2, 90.0, 95.8, 102.5, 96.6, 90.5, 93.9, 113.9, 105.5, 93.1 | 111.2, 111.2, 111.9, 111.5, 111.8, 111.8, 111.2, 111.5, 112.3, 111.7 |
| Single | Region, all outputs | 447.7, 444.3, 447.6, 471.6, 466.8, 458.8, 438.4, 452.4, 477.6, 480.1 | 275.1, 274.1, 275.0, 275.2, 274.7, 274.3, 274.1, 273.7, 274.9, 275.2 |
| Single | HEADLESS-1 | 447.7, 444.3, 447.6, 471.6, 466.8, 458.8, 438.4, 452.4, 477.6, 480.1 | Same process |
| Single | Editor zoom | 5.3, 5.1, 4.3, 5.2, 2.4, 5.3, 5.5, 4.5, 5.2, 4.9 | 173.4, 167.9, 167.9, 173.6, 173.2, 173.2, 162.5, 173.6, 173.5, 173.2 |
| Single | Editor rectangle drag | 10.3, 10.4, 9.7, 6.2, 9.6, 10.8, 10.4, 10.2, 9.8, 9.7 | 232.0, 237.3, 231.7, 231.8, 237.5, 237.8, 237.1, 237.4, 237.2, 237.4 |
| Single | Editor Copy | 1671.6, 1606.0, 1602.5, 1742.8, 1639.1, 1597.5, 1596.7, 1593.5, 1597.8, 1592.7 | 244.1, 251.0, 249.9, 249.7, 249.9, 249.7, 249.6, 249.7, 249.6, 250.1 |
| Single | Editor Save | 1634.1, 1683.0, 1634.5, 1635.1, 1665.5, 1612.5, 1595.8, 1599.6, 1623.2, 1620.9 | 232.4, 237.7, 232.0, 237.7, 237.8, 237.8, 238.0, 238.1, 237.7, 237.6 |
| Mixed | Launcher | 94.6, 108.0, 110.6, 104.3, 112.3, 103.6, 108.8, 100.4, 104.0, 110.3 | 111.5, 111.6, 111.1, 110.8, 111.1, 110.9, 111.5, 110.9, 110.7, 111.6 |
| Mixed | Region, all outputs | 1117.0, 1141.4, 1171.2, 1153.1, 1133.7, 1184.9, 1163.0, 1140.5, 1130.2, 1148.8 | 341.9, 349.4, 341.0, 348.2, 348.4, 348.4, 340.7, 309.4, 349.0, 309.7 |
| Mixed | HEADLESS-1 | 1088.7, 1113.0, 1143.2, 1127.4, 1105.3, 1155.8, 1134.3, 1116.5, 1101.6, 1119.2 | Same process |
| Mixed | HEADLESS-2 | 1117.0, 1141.4, 1171.2, 1153.1, 1133.7, 1184.9, 1163.0, 1140.5, 1130.2, 1148.8 | Same process |
| Mixed | Editor zoom | 3.3, 5.2, 3.9, 4.5, 4.2, 3.1, 3.1, 5.2, 4.4, 3.7 | 268.4, 268.3, 268.4, 268.3, 268.1, 268.2, 262.8, 268.2, 268.4, 262.8 |
| Mixed | Editor rectangle drag | 14.0, 14.9, 17.9, 16.3, 18.5, 17.4, 17.7, 15.1, 17.7, 19.3 | 330.1, 331.2, 324.0, 329.3, 330.8, 329.7, 330.7, 330.2, 325.4, 330.1 |
| Mixed | Editor Copy | 3295.4, 3280.7, 3372.2, 3349.0, 3282.4, 3379.6, 3398.1, 3372.8, 3326.5, 3326.8 | 356.9, 350.2, 356.4, 355.5, 358.1, 357.6, 350.4, 357.4, 357.0, 351.9 |
| Mixed | Editor Save | 3302.0, 3441.6, 3382.4, 3405.1, 3285.0, 3404.8, 3385.9, 3382.3, 3325.0, 3362.1 | 330.9, 329.9, 331.6, 330.8, 325.4, 329.2, 324.9, 324.5, 329.2, 330.5 |

</details>

### Physical mixed-scale labwc acceptance

The [Wayland capture validation](2026-12-09-wayland-capture-validation.md)
verified cross-output crop and mark alignment, cancellation, and physical
disconnect and reconnect recovery on native labwc at 1.25× and 1.5×.
Packaging and hosted release work remain later milestones.

### Documentation follow-up

- [x] Clarified launcher and CLI region confirmation, editor colors, and export defaults in the [quick start](../../README.md) and [user guide](../USAGE.md).
- [x] Updated the sanitizer count and corrected links to the [Hyprland procedure](../DEVELOPMENT.md#check-delayed-region-capture-on-hyprland) and [support matrix](../USAGE.md#wayland-support).
- [x] `task test -- -R '^(cli|editor|region-overlay)$'` passed all three entries. `task run -- --help` matched the documented flags and targets, and `task run PRESET=release -- --version` reported `holonight-screenshot 0.1.0`. `ctest --preset asan-ubsan -N` listed ten entries. Changed relative links, anchors, and `git diff --check` passed.
