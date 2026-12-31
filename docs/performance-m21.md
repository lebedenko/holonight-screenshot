# M21 — Incremental canvas rendering

**Recommendation.** Keep the current provider. Neither prototype achieved
the required 30% reduction in mixed-layout drawing latency. Patches made
movement and resizing faster in both mixed workloads, but drawing still
took about one frame and gesture completion became slower.

## Reproduce

Run from the component root on Linux with Qt 6.12.1, CMake, Ninja, the
[normal build dependencies](DEVELOPMENT.md), Sway, grim, wlr-randr,
wl-clipboard, D-Bus, Python, NumPy and Pillow. Use a fresh `build/m21`
directory and allow private local sockets. The script copies the sources,
instruments the copy and builds a single RelWithDebInfo executable. The
three modes share the same editor, event handling and export code.

```sh
mkdir -p build/m21
cd build/m21
python3 ../../tests/canvas_probe.py build
for action in measure verify; do
  for layout in 1 2; do
    dbus-run-session --config-file=../../tests/fixtures/dbus-session.conf -- \
      sh ../../tests/png_sway.sh "$layout" python3 ../../tests/canvas_probe.py "$action"
  done
done
python3 ../../tests/canvas_report.py
```

The [driver](../tests/canvas_probe.py) writes per-process logs, captures
and private state under the working directory. `rebuild` refreshes the
[test-only header](../tests/canvas_probe.h) in an existing copy. For a
new source revision use a fresh directory. The [report](../tests/canvas_report.py)
requires all 144 timing runs and rejects missing motion samples and fallbacks.

## Method

The [M13 sequence](performance-v0.2.0.md) ran on an i9-9900K with 16
logical CPUs, Linux 7.3.11-arch1-2, Sway 1.12, pixman and Qt Quick software
rendering. A tiled seed-17 RGB noise fixture fills each output. The
[single layout](../tests/png_sway.sh) has one 3840 × 2160 output at 1×.
The mixed layout has 1920 × 1080 at 1× beside 3840 × 2160 at 2×. Grim
captures a 7680 × 2160 desktop. Each workload rotates provider, patch and
tiles by one position per trial. The first two rounds warm up the system.
The remaining ten rounds use fresh processes, with 500 ms for compositor
settling after each exit.

The editor zooms once from Fit, pans 20 pixels with the middle button and
draws a rectangle from (1720, 800) to (1820, 850) in five motions. It moves
the rectangle by (20, 20), then resizes it to 140 × 70. The layered case
starts with a translucent ellipse under the rectangle and adds a translucent
rectangle above it before moving. The probe checks the selected mark and
final bounds. It then changes width, opens and closes the color popover and
adds 40 width edits. Copy and Save run separately during verification.

- **Provider** calls the existing image provider and full canvas renderer.
- **Patch** caches the original and lower marks at gesture start. It restores
  the union of the old and new footprints, then paints the active and higher
  marks in order. The margin includes half the stroke width and two pixels
  for antialiasing. The path includes arrow wings.
- **Tiles** replays the stack from the source on intersecting 256 × 256
  tiles. The backing image preserves gaps when Qt coalesces several dirty
  rectangles into one clip. Both prototypes clip in source coordinates and
  subtract the crop origin for display. Commit, cancellation and history
  changes return to full rendering. Unsupported documents use the full path.

Each motion starts at document input and ends at Qt Quick's first
`afterFrameEnd` with the corresponding painted revision. Start and finish
include setup and cleanup. Paint measures provider rendering or the
painted item's CPU work, including patch cache setup on start. It excludes
subsequent scene composition. Pixels count the source area recomposed,
including clipped tiles. Peak RSS is the process high-water mark through
the history edits, before export. It includes capture and editor startup.

## Results

Each pair gives the median and nearest-rank p95. Times are milliseconds,
pixels are source pixels, and the budget column counts individual motions
at or below 16.7 ms. Drawing pools 50 motions. Each other motion, start
and finish has ten samples. Percentage changes follow draw, move, resize
order. Negative values indicate savings.

### Single · empty

| Mode | Gesture | Motion | Start | Finish | Paint | Pixels | ≤16.7 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| provider | draw | 16.69/16.94 | 24.66/56.28 | 29.80/31.99 | 4.43/8.53 | 8,294,400/8,294,400 | 26/50 |
| provider | move | 9.75/10.62 | 24.67/25.72 | 21.38/22.31 | 5.70/6.36 | 8,294,400/8,294,400 | 10/10 |
| provider | resize | 10.00/10.28 | 22.61/23.02 | 22.08/22.49 | 5.15/5.72 | 8,294,400/8,294,400 | 10/10 |
| patch | draw | 17.03/24.87 | 18.66/29.47 | 41.80/60.88 | 0.05/0.21 | 2,584/6,264 | 17/50 |
| patch | move | 3.91/5.98 | 23.37/24.38 | 25.95/27.70 | 0.05/0.06 | 9,984/9,984 | 10/10 |
| patch | resize | 5.75/6.22 | 16.91/17.34 | 27.79/28.31 | 0.05/0.06 | 11,544/11,544 | 10/10 |
| tiles | draw | 17.28/25.28 | 19.87/24.90 | 52.67/65.89 | 0.23/0.76 | 65,536/131,072 | 16/50 |
| tiles | move | 6.04/6.71 | 19.88/21.05 | 27.59/27.71 | 0.24/0.25 | 131,072/131,072 | 10/10 |
| tiles | resize | 7.26/7.99 | 13.70/15.39 | 27.52/28.08 | 0.23/0.26 | 131,072/131,072 | 10/10 |

- Provider peak RSS 388.14/388.65 MiB (+0.00 MiB). Motion change +0.0%, +0.0%, +0.0%.
- Patch peak RSS 388.18/388.55 MiB (+0.04 MiB). Motion change +2.1%, -59.9%, -42.5%.
- Tiles peak RSS 419.74/420.54 MiB (+31.60 MiB). Motion change +3.6%, -38.1%, -27.4%.

### Single · layered

| Mode | Gesture | Motion | Start | Finish | Paint | Pixels | ≤16.7 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| provider | draw | 16.71/17.06 | 19.00/19.63 | 21.75/23.26 | 4.52/4.93 | 8,294,400/8,294,400 | 25/50 |
| provider | move | 8.91/9.17 | 20.28/21.40 | 21.64/22.37 | 5.19/5.32 | 8,294,400/8,294,400 | 10/10 |
| provider | resize | 11.50/11.70 | 16.90/17.62 | 29.06/32.07 | 4.56/4.75 | 8,294,400/8,294,400 | 10/10 |
| patch | draw | 16.82/24.96 | 18.30/19.22 | 28.44/54.18 | 0.05/0.21 | 2,584/6,264 | 16/50 |
| patch | move | 4.20/5.45 | 23.18/24.55 | 25.98/28.33 | 0.07/0.07 | 9,984/9,984 | 10/10 |
| patch | resize | 8.81/9.76 | 15.59/16.56 | 29.29/30.11 | 0.07/0.08 | 11,544/11,544 | 10/10 |
| tiles | draw | 17.49/26.71 | 18.71/19.21 | 53.34/57.60 | 0.27/1.69 | 65,536/131,072 | 12/50 |
| tiles | move | 5.87/8.70 | 15.18/16.56 | 26.97/27.63 | 0.44/0.57 | 131,072/131,072 | 10/10 |
| tiles | resize | 12.54/13.10 | 12.42/14.08 | 29.18/30.14 | 0.44/0.46 | 131,072/131,072 | 10/10 |

- Provider peak RSS 422.44/422.91 MiB (+0.00 MiB). Motion change +0.0%, +0.0%, +0.0%.
- Patch peak RSS 389.29/389.75 MiB (-33.15 MiB). Motion change +0.7%, -52.8%, -23.4%.
- Tiles peak RSS 421.23/421.71 MiB (-1.21 MiB). Motion change +4.6%, -34.0%, +9.0%.

### Mixed · empty

| Mode | Gesture | Motion | Start | Finish | Paint | Pixels | ≤16.7 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| provider | draw | 16.26/16.44 | 21.25/23.60 | 37.94/38.76 | 9.46/10.14 | 16,588,800/16,588,800 | 50/50 |
| provider | move | 11.66/12.06 | 27.80/29.03 | 29.92/31.11 | 9.51/9.84 | 16,588,800/16,588,800 | 10/10 |
| provider | resize | 12.27/12.58 | 21.66/22.47 | 31.15/33.17 | 9.68/9.98 | 16,588,800/16,588,800 | 10/10 |
| patch | draw | 16.30/18.07 | 23.15/23.96 | 63.57/73.27 | 0.04/0.12 | 2,584/6,264 | 37/50 |
| patch | move | 3.99/4.44 | 28.68/30.41 | 37.74/38.18 | 0.05/0.06 | 9,984/9,984 | 10/10 |
| patch | resize | 2.24/3.93 | 21.90/23.46 | 34.85/37.72 | 0.05/0.06 | 11,544/11,544 | 10/10 |
| tiles | draw | 16.37/20.21 | 18.62/19.48 | 65.00/71.79 | 0.20/0.88 | 65,536/131,072 | 31/50 |
| tiles | move | 4.19/4.54 | 18.44/19.93 | 37.59/38.47 | 0.25/0.31 | 131,072/131,072 | 10/10 |
| tiles | resize | 5.85/6.60 | 12.06/12.95 | 37.61/38.02 | 0.26/0.32 | 131,072/131,072 | 10/10 |

- Provider peak RSS 892.53/892.70 MiB (+0.00 MiB). Motion change +0.0%, +0.0%, +0.0%.
- Patch peak RSS 743.52/743.80 MiB (-149.00 MiB). Motion change +0.3%, -65.8%, -81.7%.
- Tiles peak RSS 743.40/743.59 MiB (-149.12 MiB). Motion change +0.7%, -64.1%, -52.4%.

### Mixed · layered

| Mode | Gesture | Motion | Start | Finish | Paint | Pixels | ≤16.7 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| provider | draw | 16.22/16.49 | 20.69/24.05 | 30.51/31.37 | 9.69/10.26 | 16,588,800/16,588,800 | 50/50 |
| provider | move | 12.45/13.14 | 23.61/24.13 | 30.82/31.84 | 10.46/10.96 | 16,588,800/16,588,800 | 10/10 |
| provider | resize | 12.84/13.48 | 20.41/20.98 | 33.47/34.38 | 10.34/10.77 | 16,588,800/16,588,800 | 10/10 |
| patch | draw | 16.27/17.24 | 21.48/24.28 | 44.23/66.79 | 0.04/0.10 | 2,584/6,264 | 41/50 |
| patch | move | 3.57/8.79 | 24.34/29.72 | 38.35/38.97 | 0.07/0.07 | 9,984/9,984 | 10/10 |
| patch | resize | 3.91/4.13 | 20.66/24.95 | 38.56/39.44 | 0.07/0.09 | 11,544/11,544 | 10/10 |
| tiles | draw | 16.45/19.53 | 18.53/30.47 | 44.06/61.11 | 0.41/1.90 | 65,536/131,072 | 38/50 |
| tiles | move | 6.95/7.40 | 14.16/18.68 | 38.02/38.63 | 0.47/0.51 | 131,072/131,072 | 10/10 |
| tiles | resize | 11.35/11.97 | 10.82/11.45 | 38.17/39.96 | 0.46/0.51 | 131,072/131,072 | 10/10 |

- Provider peak RSS 896.15/896.30 MiB (+0.00 MiB). Motion change +0.0%, +0.0%, +0.0%.
- Patch peak RSS 812.71/812.83 MiB (-83.44 MiB). Motion change +0.3%, -71.4%, -69.6%.
- Tiles peak RSS 749.35/749.50 MiB (-146.80 MiB). Motion change +1.4%, -44.2%, -11.6%.

## Decision

Both prototypes passed the single-display limit of the larger of 10% or 2 ms
for every motion. Both stayed within the additional median peak RSS limits
of 31.64 MiB single and 63.28 MiB mixed. The tile result on the empty single
display was within 0.05 MiB of the limit. Negative RSS differences reflect
the process high-water mark, which includes temporary full-image allocations.
They do not measure retained canvas memory.

On mixed layouts the drawing target was 11.38 ms empty and 11.35 ms layered.
The patch's median paint time fell from about 9.5 ms to 0.04 ms, yet the
end-to-end median stayed at 16.3 ms. The limiting interval is outside
recomposition. Consecutive motions wait for frame submission, and the
remaining time includes Qt Quick scheduling, scaling and scene composition.
The probe cannot apportion that interval. Full rendering at commit also
costs time. The mixed empty drawing finish rose from 37.94 ms to 63.57 ms
with patches and 65.00 ms with tiles.

The patch met the mixed motion targets for moving and resizing. Tiles met
the movement target and the empty resize target, but layered resizing
improved only 11.6%. All movement and resize samples met 16.7 ms. Both
prototypes met the drawing budget at the median on mixed layouts and
missed it on single displays. Their mixed drawing p95 exceeded the budget
in both workloads. Neither merits a production milestone.

## Correctness

All 12 verification processes passed, with 1,542 frame checks and 48
export comparisons. Each prototype used the full renderer three times
per process for the callout draft and the start and motion of an arrow
over blur and redaction. There were no fallbacks in the measured gestures.

The verification process compares each submitted gesture step with
`EditorDocument::render(true)`. It checks the provider image or the actual
painted surface in premultiplied ARGB and compares the source image profile.
For both prototypes it grabs the Qt Quick window, forces a full repaint of
the same item and compares the window pixels. This checks partial updates
against a full repaint at the same scale and pan. The probe also checks
that a reference paint occurred.

The additional workload uses a 1014 × 1038 crop with an odd origin, a
translucent patch, Display P3 and 46-pixel strokes. On the mixed desktop
the crop crosses source x=3840. At Fit and 75% zoom the probe draws pen,
rectangle, ellipse, line and arrow marks, changes direction across tile
boundaries, cancels, repeats, commits, undoes and redoes. It also checks
reset, a callout draft, blur and opaque redaction. Copy and Save are
decoded and compared with the committed `render()` in straight RGBA8888,
including the profile, for the desktop and the cropped document.

The measurements cover software frame submission on headless Sway.
Physical GPU presentation and real mixed-DPI input remain unmeasured.
