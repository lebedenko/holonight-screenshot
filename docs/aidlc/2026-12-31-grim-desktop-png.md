# Grim desktop PNG level 0

Status: Verified

## Inception

Apply the [M18 recommendation](2026-12-31-desktop-acquisition-profiling.md) to the temporary Screen and Region stream. Reduce time to readiness by trading compression for local pipe throughput. Preserve scale, cursor policy, layout validation, deadlines, cancellation, decoding and frame ownership. Keep native Desktop, Window, Active Window, Copy and Save behavior and public interfaces unchanged. M19 remains next and M16 deferred.

### Acceptance criteria

- [x] Verify both cursor commands, native bypass and failure handling. Check production CLI Save, Copy and unedited editor export.
- [x] Compare fresh level 1 and 0 probes on single and mixed-scale Sway with flat UI and seeded noise. Require lower median launch-to-ready time and at most 5% more peak RSS in every workflow and fixture. Use two warmups, ten measured rounds, alternating order and at least 80% host idle.
- [x] Match dimensions, RGBA and color space against settled Grim references for every frame and crop, including a seam.
- [x] Confirm both levels and cursor policies on physical Wayland with a stable test scene and complete, uncorrupted captures.
- [x] Pass focused and full tests, formatting, local links and diff checks.

## Construction

- [x] Update the [desktop command](../../src/capture/grim_acquisition.cpp), [tests](../../tests/grim_test.cpp) and [design](../capture.md).
- [x] Pin the [isolated probe](../../tests/desktop_profile.py) to explicit comparison levels. Check the production binary separately during verification.

## Verification and handoff

### Production and focused tests

From the component root, run `task test -- -R '^(capture|grim|region|region-overlay|region-preview|session|cli)$'`. The sandbox denied private Wayland socket creation. All seven suites passed with socket access, including the native Desktop snapshot test with no Grim helper, failed snapshot handling, layout changes, timeout and cancellation.

On private single-output Sway, the uninstrumented `build/dev/apps/screenshot/holonight-screenshot` ran through a PATH wrapper that logged arguments and forwarded to `/usr/bin/grim`. All desktop calls used `-s 1 -t png -l 0 -`. With the flat UI fixture, each 3840×2160 output matched the direct PNG reference in RGBA and color metadata. A helper returning invalid PNG data caused exit 1 and produced no file. The session test also checked preservation of an existing destination.

Run these commands inside the private Sway session from the measurement directory, with `out/tests/png-benchmark desktop ui.png` running in the background. Focus the editor before sending Save.

```sh
app=../dev/apps/screenshot/holonight-screenshot
grim -s 1 -t png -l 1 direct.png
"$app" --target screen --delay-ms 0 --output saved.png
"$app" --target screen --delay-ms 0
wl-paste --type image/png > copied.png
"$app" --target screen --delay-ms 0 --editor --output "$PWD/editor.png" &
sleep 2
swaymsg '[title=HoloNight]' focus
wtype -s 350 -M ctrl -k s -m ctrl -s 500
wait "$!"
```

### Physical gate

On labwc 0.20.3 with wlroots 0.20.3 and Grim 1.5.0, `wlr-randr` reported one DP-1 display at 3840×2160, origin (0, 0), normal transform, scale 1.5. The fullscreen synthetic UI had black margins. All eight captures completed within the deadline. Both builds matched the direct references exactly for the full frame and the 750×450 Region crop. The level 0 stream transferred 24,925,484 bytes in every run, up from 330,130. The pointer was hidden, so the two cursor references were identical. A second physical output was unavailable.

### Comparison method

Use the [M18 setup](2026-12-31-desktop-acquisition-profiling.md) with Sway 1.12, pixman, Qt software rendering, zero delay and the same flat UI and seed-17 noise fixtures. Both fixture hashes matched M18. Single used 3840×2160 at scale 1. Mixed used 1920×1080 at scale 1 and 3840×2160 at scale 2, with the seam at logical x = 1920. The desktop raster was 7680×2160.

From a fresh directory under `build/`, run `python3 ../../tests/desktop_profile.py build`. For this check, copy the resulting `probe` tree twice and fix the mode override in each isolated `grim_acquisition.cpp` to `arguments[5] = QStringLiteral("1");` or `arguments[5] = QStringLiteral("0");`. Build each copy with `cmake -S probe1 -B out1 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON` and `cmake --build out1 -j 6 --target holonight-screenshot`, substituting 0 for the candidate.

For the extra checks, retain a shared QImage of the frozen desktop after the `frozen` event. After the `result` event, compare this image and the delivered result to the corresponding direct PNGs using QImage size, QColorSpace equality and exact RGBA8888 equality. The direct images had no embedded color space. Use `grim -s SCALE -t png -l 1 [-c] reference.png` and add `-g '240,180 500x300'` for an interior crop or `-g '1700,180 500x300'` for the seam. On labwc run both binaries with `M18_X=240`, `--target screen` or `--target area`, `--delay-ms 0 --output result.png` and repeat with `--include-cursor`.

For the headless repeat, alternate the starting level each round. Let the fixture settle before and after tiling and wait 500 ms for repaint before each launch. Retry below 80% aggregate host idle. Use the [report script](../../tests/desktop_profile_report.py) on the `repeat` logs. The local verification drivers and raw logs are in `build/grim-zero/`.

```sh
cd build/grim-zero
python3 ../../tests/desktop_profile.py build
python3 verify.py build
sh matrix.sh
python3 report.py
dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh sway.sh 1 python3 production.py
QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software XDG_STATE_HOME="$PWD/physical-state" XDG_CONFIG_HOME="$PWD/physical-config" python3 verify.py labwc ui
```

The local `sway.sh` uses the [private Sway launcher](../../tests/png_sway.sh) with a shorter runtime path under `/tmp` to fit the IPC socket. The drivers require fresh output folders and the M18 fixtures. For the standard comparison using the tracked driver alone, run the following for each layout and fixture with one or two outputs as appropriate.

```sh
dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- sh sway.sh 2 python3 ../../tests/desktop_profile.py repeat mixed noise
python3 ../../tests/desktop_profile_report.py repeat
```

### Results

Each pair shows level 1 → level 0. Launch time ends at Screen delivery or Region readiness. RSS is the application's peak through result delivery, before pixel verification. The last column gives the largest peak across ten measured launches.

| Layout and input | Workflow | Median launch (ms) | Median pipe bytes | Median RSS (MiB) | Maximum RSS (MiB) |
| --- | --- | ---: | ---: | ---: | ---: |
| Single UI | Screen | 232.0 → 120.7 | 263,045 → 24,925,484 | 108.66 → 108.64 | 108.84 → 108.73 |
| Single UI | Region | 310.1 → 197.5 | 263,045 → 24,925,484 | 295.11 → 295.01 | 295.34 → 295.44 |
| Single noise | Screen | 748.6 → 120.8 | 24,929,449 → 24,925,484 | 108.52 → 108.67 | 108.85 → 108.89 |
| Single noise | Region | 830.0 → 197.1 | 24,929,449 → 24,925,484 | 295.12 → 295.04 | 295.40 → 295.30 |
| Mixed UI | Screen | 624.7 → 286.2 | 741,613 → 66,461,390 | 172.00 → 172.70 | 172.25 → 172.91 |
| Mixed UI | Region | 716.2 → 379.1 | 741,613 → 66,461,390 | 353.09 → 352.96 | 353.36 → 353.41 |
| Mixed noise | Screen | 2744.8 → 285.4 | 55,807,019 → 66,461,390 | 171.96 → 172.55 | 172.17 → 172.72 |
| Mixed noise | Region | 2812.9 → 383.9 | 55,807,019 → 66,461,390 | 352.79 → 352.80 | 353.34 → 353.23 |

All 192 accepted captures matched their references, including 32 warmups and 24 mixed-scale seam crops. Both retries also matched. The minimum accepted idle fraction was 83.38%. Median launch time fell by 48–90% for Screen and 36–86% for Region. The largest increase was 0.41% for median peak RSS and 0.38% for the maximum, both below 5%.

### Repository checks

From the component root, `task test` passed all 12 tests in 77.23 seconds with private Wayland socket access. `task format-check`, `python3 -m py_compile tests/desktop_profile.py`, `python3 build/grim-zero/links.py` (542 local links and Markdown anchors) and `git diff --check` passed.

The candidate meets the rollout criteria. Retain level 0 for the temporary desktop stream.

Rollback restores level 1 in the command, assertions and design.
