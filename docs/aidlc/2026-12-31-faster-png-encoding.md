# M17 — Faster lossless PNG encoding

Status: Verified

## Inception

Measure PNG encoding separately for Copy and Save in direct captures and editor exports. Follow the [M13 baseline](../performance-v0.2.0.md). Keep acquisition, rendering, notifications and the installed encoder API outside the change.

### Acceptance criteria

- [x] Compare the untouched Qt default and ten explicit settings on five fixed images. Decode every output and verify dimensions, pixels, alpha and color space.
- [x] Require median wall and thread CPU ratios of at most 0.80 across equally weighted fixtures. Limit each fixture to 1.05 times default encoding time and peak RSS, and 1.25 times default bytes for Copy or 1.10 for Save. Prefer smaller output within 3% of the fastest passing time. Confirm in reverse order or retain the default.
- [x] Verify snapshot isolation, atomic replacement, helper failures and clipboard lifetime. Check shortcut and zoom medians on both M13 layouts against baseline plus the larger of 10% or 2 ms.

## Construction

- [x] Add the opt-in [benchmark](../../tests/png_benchmark.cpp), [fixture generator](../../tests/png_fixtures.py) and [sweep](../../tests/png_sweep.py).
- [x] Extend [PNG round trips](../../tests/png_output_test.cpp) and [editor exports](../../tests/session_test.cpp) to cover edits during Save and Copy.
- [x] Record timings and retain the untouched Qt default for both paths. Shared private encoding and clipboard handoff keep the benchmark on the application code path.
- [x] Verify the editor and CLI in isolated Sway, run repository checks and update the [roadmap](../roadmap.md).

## Verification and handoff

### Reproduction

Run from the component root on an idle Linux host. The benchmark is excluded from default builds and CTest. Use a fresh build directory for each sweep. The scripts use Python, Pillow and NumPy for fixture generation and measurement, with no new application dependencies.

```sh
cmake -S . -B build/m17/out -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON
cmake --build build/m17/out --target png-benchmark
cd build/m17
dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh 2 python3 ../../tests/png_fixtures.py
for path in copy save; do
  dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh 2 python3 ../../tests/png_sweep.py "$path"
done
```

Use `--finalist N` for the reverse comparison and `--summary` to recompute results from CSV. Each fixture and destination has two warmup rounds and ten measured rounds, rotating the first setting by one each round. The repeat starts with the candidate and alternates. Each sample runs in a new process. The initial pilot overlapped a compiler job and was excluded. The sweep retries samples with less than 80% aggregate idle CPU time in `/proc/stat`.

The [private writer](../../src/capture/png_encoder_p.h) leaves compression untouched for the default. [Qt 6.12.1](https://github.com/qt/qtbase/blob/v6.12.1/src/gui/image/qpnghandler.cpp#L974-L987) maps 0, 11, 21, 31, 41, 51, 61, 71, 81 and 91 to levels 0 through 9 using integer division by 91 after multiplication by 9. Measure wall and thread CPU time around the writer and process peak RSS before delivery and validation. Time the [clipboard handoff](../../apps/screenshot/png_output.cpp) or atomic commit separately. Compare the decoded PNG with a default reference and the source in RGBA64, including the color space.

### Fixtures

Intel i9-9900K, 16 logical CPUs, GCC 16.2.1, Qt 6.12.1, libpng 1.6.59, zlib 1.4, Sway 1.12 with pixman, grim 1.5.0, wl-clipboard 2.3.0, ImageMagick 7.1.2.39, Python 3.14, Pillow 13.0.0 and NumPy 2.6.0.

| Input | Recipe | SHA-256 |
| --- | --- | --- |
| UI | 3840 × 2160, solid header and sidebar, 80 document tiles | `965c35e2078a85a26b822f42067ace606cd6a28c414c23bea060d14849fd2eb7` |
| Code | 3840 × 2160, first 216 lines of [workflow.cpp](../../apps/screenshot/workflow.cpp) in three columns | `d14b741394227f84a95bf04a2c02a6f8b937a3e05afc58d5dd602fa79c9349ea` |
| Photo | Local ImageMagick mountains.jpg, native 1500 × 1000 | `6835b0d07eaa1694f2b56567385dbb941122c605dc6da8e34f9576c5b62a5062` |
| Noise | 3840 × 2160 RGB, NumPy default_rng seed 17 | `89c4e9eff34e1dae98150d9b52f5c789fd720bf7455b7874f3520befcec3a09b` |
| Mixed | 7680 × 2160, noise windows on 1920 × 1080 at 1× and 3840 × 2160 at 2×, grim after one second | `a1929f1f3251819bff6922ede9e7383a81ad8481ea0de234965bbb69b13666f8` |

UI and code use DejaVu Sans Mono at 24 raster pixels. Font SHA-256 `b5babc084554ebdd142fe099d8b7c573ff161738bca913723d3e84f5c3df1c78`. Source SHA-256 `4c62ded23815d697fd364d434a49d6bb0c3f9fedb7ba2201f5a4e32da5d2e084`.

### Copy sweep

All 660 samples passed decoding. The minimum accepted idle fraction was 80.17%. Setting 61 produced the same byte counts as the untouched default on every fixture, consistent with level 6. The table gives medians across ten measured rounds. Encoding and handoff are in milliseconds. Peak RSS is in KiB.

| Fixture | Qt setting | Wall | Thread CPU | Bytes | RSS | Handoff |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| UI | Default | 187.86 | 186.46 | 174273 | 77934 | 1.89 |
| UI | 51 | 181.61 | 180.70 | 173575 | 78018 | 1.81 |
| Code | Default | 230.59 | 230.07 | 846765 | 78508 | 2.10 |
| Code | 51 | 207.40 | 206.42 | 857258 | 78576 | 2.12 |
| Photo | Default | 293.31 | 292.65 | 1926786 | 53626 | 2.36 |
| Photo | 51 | 194.78 | 194.32 | 1986936 | 53636 | 2.32 |
| Noise | Default | 705.96 | 704.27 | 24929495 | 103226 | 8.23 |
| Noise | 51 | 705.33 | 703.52 | 24929495 | 103532 | 8.11 |
| Mixed | Default | 3204.01 | 3190.88 | 53532640 | 163948 | 15.04 |
| Mixed | 51 | 3197.55 | 3183.01 | 53532640 | 163958 | 15.21 |

No Copy setting qualified. Settings 0–31 exceeded the size limit on the flat UI. Settings 41 and 51 were within 3% of each other, with 51 producing fewer total bytes. Neither approached the 20% target. Higher settings failed the speed requirement.

### Save sweep

| Fixture | Qt setting | Wall | Thread CPU | Bytes | RSS | Commit |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| UI | Default | 186.54 | 186.15 | 174273 | 77730 | 13.41 |
| UI | 51 | 182.10 | 181.72 | 173575 | 77690 | 13.40 |
| Code | Default | 228.45 | 227.93 | 846765 | 77758 | 13.58 |
| Code | 51 | 206.68 | 206.23 | 857258 | 77630 | 13.59 |
| Photo | Default | 295.46 | 294.47 | 1926786 | 51608 | 14.03 |
| Photo | 51 | 193.88 | 193.37 | 1986936 | 51608 | 13.96 |
| Noise | Default | 709.34 | 707.57 | 24929495 | 77680 | 21.90 |
| Noise | 51 | 705.96 | 703.63 | 24929495 | 77692 | 21.96 |
| Mixed | Default | 3168.28 | 3159.70 | 53532640 | 110096 | 32.19 |
| Mixed | 51 | 3161.29 | 3152.86 | 53532640 | 110178 | 32.06 |

### Settings compared

Each percentage is the change from the same destination’s default. Negative values mean faster encoding. The first four columns use the median of five per-fixture ratios. The last three columns show the largest ratio across both destinations and all fixtures.

| Qt | Copy wall | Copy CPU | Save wall | Save CPU | Max time | Max bytes | Max RSS |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | -68.0% | -68.0% | -67.5% | -67.5% | 0.682× | 143.026× | 1.324× |
| 11 | -31.3% | -31.3% | -30.8% | -30.8% | 0.940× | 1.510× | 1.012× |
| 21 | -26.3% | -25.9% | -26.1% | -26.1% | 0.928× | 1.501× | 1.012× |
| 31 | -26.5% | -26.2% | -25.6% | -25.7% | 0.927× | 1.488× | 1.012× |
| 41 | -3.5% | -3.0% | -2.0% | -2.0% | 0.999× | 1.056× | 1.003× |
| 51 | -3.3% | -3.1% | -2.4% | -2.4% | 0.999× | 1.031× | 1.003× |
| 61 | +0.1% | +0.5% | -0.3% | -0.4% | 1.018× | 1.000× | 1.001× |
| 71 | +1.7% | +2.2% | +2.0% | +1.7% | 1.306× | 1.000× | 1.002× |
| 81 | +20.7% | +21.1% | +22.7% | +22.2% | 2.768× | 1.000× | 1.002× |
| 91 | +66.4% | +67.2% | +66.8% | +66.8% | 4.170× | 1.000× | 1.002× |

Wall time ratios by fixture, Copy followed by Save.

| Qt | UI | Code | Photo | Noise | Mixed |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 0.653 / 0.682 | 0.557 / 0.582 | 0.106 / 0.105 | 0.320 / 0.325 | 0.167 / 0.171 |
| 11 | 0.741 / 0.745 | 0.687 / 0.692 | 0.268 / 0.263 | 0.940 / 0.920 | 0.651 / 0.655 |
| 21 | 0.737 / 0.739 | 0.688 / 0.697 | 0.300 / 0.297 | 0.928 / 0.921 | 0.748 / 0.755 |
| 31 | 0.735 / 0.744 | 0.701 / 0.708 | 0.422 / 0.418 | 0.920 / 0.927 | 0.804 / 0.805 |
| 41 | 0.965 / 0.980 | 0.890 / 0.888 | 0.518 / 0.510 | 0.992 / 0.989 | 0.999 / 0.993 |
| 51 | 0.967 / 0.976 | 0.899 / 0.905 | 0.664 / 0.656 | 0.999 / 0.995 | 0.998 / 0.998 |
| 61 | 1.001 / 1.000 | 0.998 / 0.997 | 1.010 / 0.994 | 0.998 / 0.994 | 1.004 / 1.018 |
| 71 | 1.017 / 1.020 | 1.060 / 1.078 | 1.306 / 1.282 | 0.998 / 0.999 | 1.004 / 0.999 |
| 81 | 1.207 / 1.227 | 1.728 / 1.749 | 2.768 / 2.758 | 1.001 / 0.996 | 0.998 / 1.013 |
| 91 | 1.664 / 1.668 | 3.724 / 3.748 | 4.170 / 4.107 | 1.012 / 1.003 | 0.983 / 1.013 |

All 660 Save samples passed decoding. The minimum accepted idle fraction was 83.53%. The default and Qt 61 wrote byte-identical files for all five fixtures. PNG stream headers for the UI grouped Qt 0 and 11 as `7801`, 21–51 as `785e`, default and 61 as `789c`, and 71–91 as `78da`. These header groups alone cannot distinguish every level. The versioned Qt source gives the exact mapping.

Neither path met the speed and size requirements together. The flat UI grew from 174273 to 259351 bytes even at Qt 31, the smallest output among settings that met the speed target. Qt 51 was the smallest output within 3% of the fastest size-compliant setting on each path. Use it for diagnostic comparisons only. The app and installed library retain the default for both direct captures and editor exports.

The initial Sway wrapper reported a shell syntax error after both sweeps finished because the script was edited while running. Both CSV files contain all 660 rows, including the expected ten measured observations per setting and fixture. The updated script passed `sh -n`.

### Reverse comparison

The diagnostic pair started with 51 and alternated order for two warmups and ten measured rounds per fixture. Both paths rejected 51 again. All 240 samples passed decoding. Copy wall and CPU ratios were 0.982 and 0.977. Save ratios were 0.968 and 0.968. Maximum byte growth was 3.12% on both paths.

```sh
for path in copy save; do
  dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh 2 python3 ../../tests/png_sweep.py "$path" --finalist 51
done
```

### Editor and CLI

From `build/m17`, build the [isolated editor probe](../../tests/png_editor_probe.py) and run each layout with a fresh Sway instance and private D-Bus session.

```sh
python3 ../../tests/png_editor_probe.py --build
for layout in 1 2; do
  dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh "$layout" python3 ../../tests/png_editor_probe.py --copy 51 --save 51
done
```

The probe copies the component sources and instruments only the isolated executable. It alternates default and 51 with two warmups and ten measured runs per destination. It follows the M13 zoom, pan, rectangle, move, resize, width, color popover and history sequence. It measures shortcut return, export completion and the next frame after zooming 60 ms into export. Fullscreen fixture windows obscured the editor in the pilot. Tiling them fills each output while allowing the floating editor to receive focus and submit frames. The private test bus has no notification service.

Median milliseconds, default followed by 51. Each zoom occurred while the export was active.

| Layout | Destination | Shortcut return | Export completion | Zoom to frame |
| --- | --- | ---: | ---: | ---: |
| Single | Copy | 6.34 / 6.22 | 1446.81 / 1465.25 | 5.45 / 5.36 |
| Single | Save | 6.24 / 6.24 | 1498.01 / 1488.93 | 5.36 / 5.48 |
| Mixed | Copy | 10.93 / 10.89 | 3183.75 / 3198.94 | 2.88 / 2.85 |
| Mixed | Save | 10.97 / 10.91 | 3153.29 / 3140.22 | 2.86 / 2.89 |

All 96 editor exports matched across settings and destinations within each layout. All shortcut and zoom medians met the latency limits. Direct CLI Copy and Save produced identical PNGs for each setting. The single-output images matched the seeded noise input and the mixed default matched the benchmark reference byte-for-byte. Copy returned the same bytes from `wl-paste --type image/png` immediately after exit and five seconds later for each setting and workflow.

### Checks

The focused `ctest --test-dir build/m17/out -R '^(png-output|editor|session)$' --output-on-failure` passed all three tests with local socket access. The first sandbox run blocked Wayland sockets. The new round-trip rows use independent destinations and compare straight RGBA at the source channel depth. The Save test edits after dispatch and before the queued completion, requests close, checks the original snapshot and confirms the later edit remains dirty until undone.

`task test` passed all 12 tests in 77.02 seconds. `task format-check`, local Markdown links and anchors, `sh -n tests/png_sway.sh` and `git diff --check` passed. The benchmark was absent from the default build and CTest. M18 is next and M16 remains deferred.
