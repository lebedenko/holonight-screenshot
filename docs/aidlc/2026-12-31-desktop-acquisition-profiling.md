# M18 — Desktop acquisition profiling

Status: Verified

## Inception

The [M13 baseline](../performance-v0.2.0.md) combines output count, scale and raster size. Separate the costs of [desktop acquisition](../capture.md) for Screen and Region. Profile the existing provider in an isolated build and recommend an improvement only after a repeated, pixel-verified comparison.

### Acceptance criteria

- [x] Measure discovery, layout checks, Grim, pipe delivery, decoding, frame ownership, overlay readiness and confirmation. Report overlapping intervals explicitly.
- [x] Compare four layouts at two matched raster sizes using seeded noise and flat UI. Run two warmups and ten fresh processes per workflow and fixture, controlling repaint and contention.
- [x] Verify Screen against a settled reference and Region against direct Grim captures within one output and across seams. Exercise the native Desktop path in session tests.
- [x] Profile Grim CPU separately and test the largest contributor with controlled variants. Publish commands, hashes, versions, medians, variability and a ranked recommendation.

## Construction

- [x] Build and rehearse isolated probes under `build/m18/`.
- [x] Collect the matrix and repeat the leading comparison.
- [x] Run focused and full checks, then update the [roadmap](../roadmap.md).

## Verification and handoff

### Reproduction

From the component root, create a fresh build directory. The [driver](../../tests/desktop_profile.py) copies the component and inserts [timing probes](../../tests/fixtures/desktop_profile.h) only into that copy. The production target and its capture behavior are unchanged.

```sh
mkdir -p build/m18
cd build/m18
python3 ../../tests/desktop_profile.py build
dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh 2 python3 ../../tests/png_fixtures.py
run_profile() {
  for layout in $2; do
    count=2
    if test "$layout" = single; then count=1; fi
    for fixture in ui noise; do
      dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh "$count" python3 ../../tests/desktop_profile.py "$1" "$layout" "$fixture"
    done
  done
}
run_profile matrix "single split wide mixed"
python3 -c 'import numpy as np; from PIL import Image; Image.fromarray(np.random.default_rng(17).integers(0,256,(2160,7680,3),dtype=np.uint8)).save("independent.png")'
dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh 2 python3 ../../tests/desktop_profile.py matrix wide independent
run_profile cpu "single split wide mixed"
dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh ../../tests/png_sway.sh 2 python3 ../../tests/desktop_profile.py cpu wide independent
run_profile variants "single mixed"
run_profile repeat "single mixed"
for run in matrix variants repeat; do
  python3 ../../tests/desktop_profile_report.py "$run"
done
```

Use a private Linux Sway session with pixman, Qt Quick software rendering, no cursor and zero delay. The [M17 generator](../../tests/png_fixtures.py) supplies the flat UI and seed-17 RGB noise. SHA-256 for UI is `965c35e2078a85a26b822f42067ace606cd6a28c414c23bea060d14849fd2eb7` and for noise is `89c4e9eff34e1dae98150d9b52f5c789fd720bf7455b7874f3520befcec3a09b`.

| Layout | Native outputs | Capture raster |
| --- | --- | --- |
| Single | 3840 × 2160 at 1× | 3840 × 2160 |
| Split | Two 1920 × 2160 at 1×, each showing its half of the input | 3840 × 2160 |
| Wide | Two 3840 × 2160 at 1×, each showing the full input | 7680 × 2160 |
| Mixed | 1920 × 1080 at 1× beside 3840 × 2160 at 2× | 7680 × 2160 |

The independent control splits one 7680 × 2160 random image across the wide outputs. Its SHA-256 is `be1aba1c54a11f0e54ccda83f1663e2f9ffee78ef4de64bfe8e8496f3cbd9e3f`.

The texture windows settle for one second before and after tiling. Each sample starts after another 500 ms for repaint. Run two warmups and ten measured processes per cell, rotating the starting workflow and variant each round. The UI Screen cold series uses a unique unused search prefix per attempt to force a fresh helper lookup. Normal runs use the private session cache. Check cache state and retry samples below 80% aggregate idle CPU time. An early split run retried a contended cold sample with the same key, detected a cache hit and stopped. The replacement split run uses a fresh key on every retry.

Validate straight RGBA dimensions and SHA-256 against a direct Grim reference at the selected scale. Region alternates between logical rectangles `240,180 500x300` and `1700,180 500x300` on dual layouts. Use direct `grim -g` for each crop. Screen ends at workflow delivery. Region ends at group readiness. The probe schedules selection 160 ms later and measures confirmation separately. It hashes the result after timing and exits before export.

The [session test](../../tests/session_test.cpp) verifies native Desktop Screen and Region through the existing mock Wayland server, including cursor requests, mapping, pixels and failure without Grim fallback. Sway provides the Grim path here, so there are no native Desktop timings.

### Measurements

Intel Core i9-9900K, 16 logical CPUs, Linux 7.3.11-arch1-2, GCC 16.2.1, Qt 6.12.1, Sway 1.12, pixman 0.46.4, Grim 1.5.0, wlr-randr 0.5.0, libpng 1.6.59, zlib 1.4, gperftools 2.19.3, Python 3.14.10, Pillow 13.0.0 and NumPy 2.6.0.

The minimum accepted host idle fractions were 80.1% in the matrix, 82.6% in the transport comparison and 84.5% in the repeat. All 264 matrix captures matched their references, including warmups, cold discovery and the independent control. Single and split output reference files were byte-identical for both inputs. The wide repeated texture compressed to 25.27 MB, independent noise to 49.86 MB and mixed noise to 55.81 MB. The independent case controls for repeated rows while the mixed case also changes source geometry and sampling.

The [report script](../../tests/desktop_profile_report.py) calculates medians over ten measured runs. Times are milliseconds. IQR is the interquartile range of acquisition or Region readiness. Startup ends at discovery dispatch. Before and after include layout queries, parsing and validation. The two parsing steps together took about 0.08–0.12 ms. Freeze measures the private frame copy. Total begins at process spawn. Region ready begins at provider start, and confirmation includes the final layout check and crop.

Launch, first byte, pipe span and drain overlap the Grim interval or immediately follow it. First byte measures dispatch to the first Qt stdout notification. Pipe span runs from the first to last notification. Drain measures process completion to the end of Qt's buffered read. The span includes Grim encoding and cannot be added to Grim time. App CPU covers provider start through delivery. Pipe CPU measures application CPU between first notification and the buffered read. RSS is process peak through result delivery, before hashing.

| Screen | Startup | Discovery | Before | Grim | After | Decode | Freeze | Acquisition | IQR | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Single ui | 19.15 | 14.49 | 0.85 | 162.11 | 2.25 | 42.72 | 3.80 | 212.26 | 4.28 | 245.23 |
| Single noise | 16.93 | 14.45 | 0.84 | 682.52 | 1.89 | 46.34 | 4.14 | 739.50 | 15.92 | 772.61 |
| Split ui | 19.61 | 14.63 | 0.87 | 161.39 | 2.21 | 42.66 | 3.76 | 211.62 | 5.35 | 245.47 |
| Split noise | 19.29 | 14.46 | 0.85 | 680.43 | 1.47 | 45.71 | 4.13 | 736.42 | 10.46 | 769.89 |
| Wide ui | 19.34 | 14.63 | 0.87 | 325.93 | 4.20 | 82.83 | 7.52 | 421.44 | 6.50 | 457.46 |
| Wide noise | 20.05 | 14.88 | 0.85 | 939.53 | 1.67 | 143.51 | 7.27 | 1097.88 | 10.84 | 1136.00 |
| Mixed ui | 19.29 | 14.64 | 0.89 | 480.01 | 2.68 | 109.68 | 7.38 | 601.66 | 5.58 | 633.08 |
| Mixed noise | 19.24 | 14.44 | 0.84 | 2229.21 | 2.92 | 460.58 | 7.40 | 2708.28 | 31.04 | 2741.71 |
| Wide independent | 19.43 | 14.85 | 0.89 | 1354.38 | 2.89 | 89.85 | 7.32 | 1462.17 | 26.28 | 1496.46 |

| Screen | Launch | First byte | Pipe span | Drain | Grim CPU | App CPU | Pipe CPU | Bytes | RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Single ui | 0.17 | 37.54 | 125.08 | 0.08 | 147.66 | 47.61 | 0.48 | 263045 | 108.76 |
| Single noise | 0.16 | 22.99 | 658.27 | 3.24 | 666.20 | 80.60 | 28.42 | 24929449 | 108.76 |
| Split ui | 0.17 | 36.99 | 124.31 | 0.08 | 147.77 | 47.73 | 0.49 | 263045 | 108.74 |
| Split noise | 0.17 | 23.65 | 655.48 | 3.34 | 663.31 | 78.78 | 27.52 | 24929449 | 108.67 |
| Wide ui | 0.17 | 63.61 | 260.95 | 0.12 | 298.48 | 91.51 | 0.73 | 397952 | 171.99 |
| Wide noise | 0.18 | 46.48 | 896.42 | 3.24 | 912.78 | 184.24 | 32.27 | 25274500 | 171.88 |
| Mixed ui | 0.17 | 94.78 | 385.39 | 0.22 | 463.10 | 119.11 | 1.30 | 741613 | 172.06 |
| Mixed noise | 0.17 | 82.01 | 2146.09 | 6.41 | 2205.19 | 541.07 | 72.53 | 55807019 | 172.00 |
| Wide independent | 0.17 | 45.31 | 1311.00 | 5.90 | 1326.18 | 158.89 | 58.99 | 49856682 | 171.99 |

| Region | Acquisition | Overlay | Ready | IQR | Total | Confirm | Verify | Crop | RSS MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Single ui | 213.40 | 72.81 | 286.07 | 5.38 | 324.84 | 47.75 | 30.73 | 0.38 | 295.07 |
| Single noise | 744.38 | 72.86 | 817.59 | 10.63 | 851.70 | 49.63 | 33.64 | 0.26 | 295.07 |
| Split ui | 213.19 | 83.20 | 296.06 | 7.49 | 333.89 | 62.55 | 34.79 | 0.34 | 298.48 |
| Split noise | 738.98 | 83.06 | 822.93 | 14.16 | 860.58 | 67.89 | 38.78 | 0.22 | 298.24 |
| Wide ui | 421.93 | 110.64 | 532.83 | 8.62 | 570.56 | 73.72 | 48.14 | 0.20 | 488.33 |
| Wide noise | 1099.65 | 110.83 | 1210.76 | 12.22 | 1248.62 | 55.27 | 37.04 | 0.23 | 488.16 |
| Mixed ui | 608.53 | 88.14 | 696.22 | 12.89 | 735.42 | 55.90 | 31.67 | 0.75 | 352.94 |
| Mixed noise | 2704.96 | 87.98 | 2793.59 | 33.77 | 2832.30 | 72.00 | 42.70 | 1.04 | 352.90 |
| Wide independent | 1462.05 | 110.68 | 1572.23 | 13.51 | 1612.74 | 76.37 | 49.13 | 0.26 | 456.74 |

| Region | Before | Grim | After | Decode | Freeze | Grim CPU | App CPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Single ui | 0.90 | 163.17 | 2.25 | 42.69 | 3.80 | 150.28 | 47.82 |
| Single noise | 0.89 | 687.33 | 2.05 | 46.40 | 4.07 | 673.16 | 84.41 |
| Split ui | 0.91 | 162.78 | 2.21 | 42.79 | 3.83 | 149.09 | 48.10 |
| Split noise | 0.87 | 680.57 | 1.96 | 46.13 | 4.03 | 664.32 | 81.49 |
| Wide ui | 0.79 | 325.42 | 4.26 | 82.22 | 7.60 | 299.19 | 91.67 |
| Wide noise | 0.89 | 941.59 | 1.47 | 144.88 | 7.34 | 913.33 | 187.86 |
| Mixed ui | 0.76 | 486.22 | 2.67 | 109.64 | 7.37 | 468.81 | 119.25 |
| Mixed noise | 0.86 | 2225.57 | 1.44 | 461.41 | 7.36 | 2198.66 | 554.50 |
| Wide independent | 0.94 | 1355.92 | 2.72 | 89.23 | 7.31 | 1327.40 | 161.36 |

| Layout | Cold discovery | Warm discovery | Cold helpers | Warm helpers |
| --- | ---: | ---: | ---: | ---: |
| Single | 20.63 | 14.49 | 20.41 | 14.29 |
| Split | 20.67 | 14.63 | 20.46 | 14.44 |
| Wide | 20.84 | 14.63 | 20.63 | 14.41 |
| Mixed | 20.58 | 14.64 | 20.36 | 14.40 |


### Grim CPU profile

Separate runs use gperftools at 499 Hz with output directed to `/dev/null`. The host lacked `perf`. The profiler counts the module containing each sampled instruction, so these are CPU shares, not elapsed time or a breakdown of the original pipe transfer.

| Layout | Fixture | Samples | libpng + zlib | pixman |
| --- | --- | ---: | ---: | ---: |
| Single | UI | 75 | 63 | 1 |
| Single | Noise | 327 | 317 | 1 |
| Split | UI | 73 | 65 | 2 |
| Split | Noise | 340 | 327 | 1 |
| Wide | UI | 149 | 134 | 3 |
| Wide | Noise | 449 | 431 | 4 |
| Wide | Independent | 645 | 619 | 4 |
| Mixed | UI | 233 | 183 | 26 |
| Mixed | Noise | 1136 | 1087 | 28 |

Grim was the largest cost in every cell. Mixed noise took 2229 ms in Grim and 461 ms in Qt decoding. Its pipe span of 2146 ms overlapped encoding, while application CPU during that interval was 73 ms. The frame copy took 7 ms. At equal raster size, splitting 4K across two outputs changed Screen acquisition by less than 4 ms for both fixtures. Region added about 10 ms of overlay setup.

At 7680 × 2160, independent uniform noise took 1462 ms to acquire versus 2708 ms for mixed noise. The mixed profile had 28 pixman samples and 1087 compression samples. The increase includes the effect of resampling on compressibility. The timings do not isolate a pure scaling penalty. On Region, overlay readiness was the next-largest cost on flat UI and on single or split noise. Decoding was second on mixed noise.

### Transport comparison

| Layout and input | Mode | Grim | Decode | Screen | IQR | Region ready | IQR | Screen total | Region total | Bytes | RSS MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Single ui | png | 163.22 | 42.62 | 213.55 | 2.91 | 284.61 | 4.89 | 246.90 | 324.45 | 263045 | 108.77 |
| Single ui | zero | 55.99 | 34.01 | 100.65 | 1.39 | 171.87 | 3.36 | 134.18 | 210.62 | 24925484 | 108.78 |
| Single ui | ppm | 40.89 | 8.47 | 59.10 | 1.60 | 130.76 | 4.64 | 92.82 | 169.30 | 24883217 | 108.69 |
| Single noise | png | 678.22 | 46.06 | 734.48 | 13.48 | 815.55 | 10.78 | 768.29 | 851.12 | 24929449 | 108.73 |
| Single noise | zero | 55.82 | 33.75 | 99.95 | 1.39 | 171.61 | 2.15 | 134.35 | 210.09 | 24925484 | 108.66 |
| Single noise | ppm | 41.49 | 8.69 | 60.17 | 1.68 | 129.19 | 3.14 | 93.48 | 167.56 | 24883217 | 108.63 |
| Mixed ui | png | 485.45 | 110.00 | 607.04 | 7.72 | 689.83 | 8.76 | 641.50 | 742.25 | 741613 | 172.01 |
| Mixed ui | zero | 182.67 | 64.78 | 266.83 | 5.09 | 355.02 | 4.19 | 301.88 | 392.88 | 66461390 | 172.79 |
| Mixed ui | ppm | 112.07 | 16.03 | 144.38 | 3.40 | 230.74 | 5.91 | 178.39 | 270.75 | 49766417 | 172.06 |
| Mixed noise | png | 2222.57 | 461.13 | 2701.55 | 41.62 | 2810.58 | 32.65 | 2735.25 | 2848.78 | 55807019 | 171.91 |
| Mixed noise | zero | 181.31 | 65.07 | 266.75 | 0.74 | 355.80 | 12.98 | 301.12 | 394.51 | 66461390 | 172.65 |
| Mixed noise | ppm | 114.19 | 16.13 | 147.53 | 1.13 | 231.96 | 1.91 | 181.66 | 270.96 | 49766417 | 171.99 |


The controlled variants use the single and mixed layouts to cover both raster sizes and the scaling case. The `png` mode uses the production Grim PNG level 1, `zero` uses PNG level 0 and `ppm` is a raw RGB control. The probe changes only the helper arguments and the corresponding decoder. The layout guard, asynchronous process handling, timeouts and frame ownership stay in place. Each comparison had two warmups and ten measured rounds.

All 192 PNG samples passed. The PPM control failed 36 of 96 checks, including every mixed Screen and seam crop. Each mixed reference has 11,996 partially transparent pixels in Screen and 600 in the seam crop. PPM lacks alpha. Its timings show a transport cost but it is unsuitable for desktop capture.

PNG level 0 increased the temporary pipe payload for flat UI from 263,045 to 24,925,484 bytes at 4K and from 741,613 to 66,461,390 bytes on mixed outputs. The mixed noise payload grew from 55,807,019 to 66,461,390 bytes. Peak Screen RSS changed by less than 1 MiB in the comparison. These transfers are local and separate from Copy and Save compression.

### Reverse comparison

| Layout and input | Mode | Grim | Decode | Screen | IQR | Region ready | IQR | Screen total | Region total | Bytes | RSS MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Single ui | zero | 56.27 | 34.14 | 100.70 | 2.72 | 172.94 | 6.67 | 134.21 | 213.46 | 24925484 | 108.75 |
| Single ui | png | 163.16 | 42.71 | 213.58 | 0.77 | 286.65 | 7.96 | 247.58 | 324.95 | 263045 | 108.71 |
| Single noise | zero | 56.77 | 33.86 | 100.63 | 1.27 | 170.91 | 3.91 | 134.46 | 209.35 | 24925484 | 108.73 |
| Single noise | png | 686.89 | 46.22 | 742.97 | 10.73 | 816.25 | 12.60 | 776.49 | 853.96 | 24929449 | 108.75 |
| Mixed ui | zero | 183.17 | 65.27 | 267.99 | 5.79 | 354.30 | 7.44 | 299.97 | 392.94 | 66461390 | 172.69 |
| Mixed ui | png | 482.71 | 109.55 | 604.80 | 7.31 | 694.80 | 8.84 | 639.37 | 734.54 | 741613 | 172.01 |
| Mixed noise | zero | 182.78 | 65.29 | 267.94 | 3.90 | 353.89 | 5.57 | 302.16 | 392.73 | 66461390 | 172.64 |
| Mixed noise | png | 2212.35 | 462.31 | 2694.89 | 28.27 | 2805.27 | 58.23 | 2728.68 | 2845.16 | 55807019 | 172.09 |


### Recommendation

The reverse comparison started with PNG level 0. All 192 captures matched their references. Across both comparisons the median launch-to-Screen time improved by 46–89% and launch-to-Region-ready time by 34–86%. In the repeat, mixed noise dropped from 2729 to 302 ms for Screen and from 2845 to 393 ms for Region. The smallest improvement was the single-output flat UI Region case, from 325 to 213 ms.

1. Prioritize a separate change to request `grim -t png -l 0` for the temporary Screen and Region pipe. Retain both layout checks, the existing decode and ownership rules, and the 15-second capture deadline. Verify the larger transfer on real desktops before rollout.
2. Reprofile after that change. The remaining costs include overlay setup and Qt decoding. The frame copy and layout parsing were small even on the largest canvas.
3. Keep the existing provider. The measurements support a change to its temporary PNG settings. The native Desktop path and final export encoding use separate mechanisms.

The results apply to the tested headless Sway configuration. Physical display timing and native Desktop performance remain outside these measurements.

### Checks

The focused native snapshot case passed. All six capture, Grim, Region, session, preview and overlay tests passed. `task test` passed all 12 tests in 76.85 seconds. `task format-check`, Python syntax checks, local Markdown links and anchors, and `git diff --check` passed. M19 is next and M16 remains deferred.
