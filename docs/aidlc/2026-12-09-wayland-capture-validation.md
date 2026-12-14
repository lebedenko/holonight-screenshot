# Wayland capture validation

Status: Verified

## Inception

Compare cursor inclusion and exclusion on Hyprland against direct grim. Verify large PNG clipboard ownership after the editor and quick capture exit. On a physical mixed-scale labwc setup, verify crop and mark alignment across outputs, cancellation, and recovery after a layout change.

During a cable pull, the Region layout query can time out before the compositor reports a changed layout. For a verification timeout, the diagnostic should explain that the monitor layout could not be verified, name the helper, and prompt the user to start a new capture once the displays are ready. Keep the existing deadline and the diagnostic for a confirmed layout change.

### Acceptance criteria

- [x] A Region layout verification timeout emits one failure with the contextual diagnostic.
- [x] A physical cable pull with both overlays open closes them, exits 1, and creates no PNG. The diagnostic reflects whether verification timed out or the layout change was confirmed.
- [x] Reconnect and restore the mixed-scale layout. A fresh cross-output crop matches the grim reference pixel for pixel.

## Construction

- [x] Documented target prerequisites, tested configurations, known limitations, and discovery in the [support matrix](../USAGE.md#wayland-support).
- [x] Ran the Hyprland comparison and the isolated Wayland clipboard check.
- [x] Add the Region verification timeout diagnostic in [GrimAcquisition](../../src/capture/grim_acquisition.cpp) and cover it with a [stalled layout helper](../../tests/grim_test.cpp).
- [x] Stage a local release build for the native labwc cable check.

## Verification and handoff

- Nested Hyprland 0.57.2, Aquamarine 0.16.0, and grim 1.5.0 ran at 1280 × 720 and 1× on the Wayland backend, with hardware cursors inactive. Compared Screen captures with and without `--include-cursor` to direct `grim -c` and `grim`, respectively. The decoded pixels around the pointer matched direct grim for both policies. Moving the pointer changed the same number of pixels under each policy at both sampled positions, consistent with the software cursor appearing in both. Differences between app and direct captures outside the pointer area were confined to a small region of changing text at the top. `--list-targets` reported Screen, Region, Window, and Active Window.
- On isolated headless Sway 1.12 at 1920 × 1080 and 1×, with wl-clipboard 2.3.0 and no clipboard manager, `wl-paste --type image/png` retrieved a 6,232,972-byte PNG after editor Copy, launcher quick capture, and direct CLI capture exited. All decoded images matched all pixels in the direct grim fixture capture. `--list-targets` reported all four targets.
- The initial native labwc run had one active physical output at 1.25×. [Earlier nested and headless tests](2026-11-24-standalone-wayland-overlay.md) covered mixed-scale region selection and cancellation.

### Physical mixed-scale labwc

Built `24f4d069c7da017266dd388c9bd53c015d2fca4d` with `task build PRESET=release` and installed it with `cmake --install build/release --prefix <temporary-prefix>`. Ran the staged CLI on native labwc 0.20.3 with wlroots 0.20.2, Qt 6.12.1, LayerShellQt 6.8.4, and grim 1.5.0. The two physical outputs were `eDP-1` at 2560 × 1600, 1.25×, and (0, 0), and `DP-3` at 3840 × 2160, 1.5×, and (2048, 0).

- `--region --output crop.png` exited 0. A drag from logical (1840, 240) to (2240, 540) across the two patterned test windows produced a 600 × 450 PNG that matched every decoded RGB pixel of `grim -s 1.5 -g '1840,240 400x300'`.
- `--region --editor --output marked.png` saved and exited 0. A line drawn between visible fiducials crossed the seam continuously in the editor and in the reopened PNG. Its exported extent aligned with both source fiducials.
- Escape with the pointer over `DP-3` closed both layers, returned keyboard focus to the previous fixture window, exited 2, and produced no PNG.
- Disabling `DP-3` with `wlr-randr --output DP-3 --off` while both overlays were open closed both layers, reported a layout-change error, exited 1, and produced no PNG. After re-enabling the output at 1.5× and (2048, 0), a fresh cross-output capture matched all 600 × 450 RGB pixels of the grim reference.
- Two physical cable pulls before the diagnostic change closed both layers and exited 1 with `wlr-randr timed out.` The second run used a fresh output path and produced no PNG. On reconnect, labwc enabled `DP-3` at 1×. After restoring 1.5× and (2048, 0), fresh cross-output captures matched the 600 × 450 grim reference pixel for pixel in both runs.
- `task test -- -R '^(cli|editor|region-overlay)$'` passed all three tests.

### Region timeout diagnostic

- The new regression test reproduced the raw `hyprctl timed out.` message before the change. After the change, `task test -- -R '^(grim|region-overlay|cli)$'` passed all three entries.
- `task test` passed all 10 entries. Clang Format and `git diff --check` passed for the changes.
- `task build PRESET=release` and installation into a fresh temporary prefix passed. The staged executable reported `holonight-screenshot 0.1.0`.
- With the staged build, a physical unplug after both overlays appeared closed both layers, exited 1, and produced no PNG at a fresh path. It reported `Output layout changed during region selection.` The stalled-helper regression separately verified the new timeout message.
- Labwc restored `DP-3` at 1× after reconnect. After reapplying 1.5×, the first injected drag used the pre-scale coordinates. A repeat after the layout settled produced a fresh 600 × 450 PNG that matched every RGB pixel of the grim reference. The final layout was `eDP-1` at 1.25× and `DP-3` at 1.5×.
