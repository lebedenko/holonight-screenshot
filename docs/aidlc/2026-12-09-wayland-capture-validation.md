# Wayland capture validation

Status: Implemented

## Inception

Compare cursor inclusion and exclusion on Hyprland against direct grim. Verify large PNG clipboard ownership after the editor and quick capture exit. On a physical mixed-scale labwc setup, verify crop and mark alignment across outputs, cancellation, and recovery after a layout change.

## Construction

- [x] Documented target prerequisites, tested configurations, known limitations, and discovery in the [README support matrix](../../README.md#wayland-support).
- [x] Ran the Hyprland comparison and the isolated Wayland clipboard check.

## Verification and handoff

- Nested Hyprland 0.57.2, Aquamarine 0.16.0, and grim 1.5.0 ran at 1280 × 720 and 1× on the Wayland backend, with hardware cursors inactive. Compared Screen captures with and without `--include-cursor` to direct `grim -c` and `grim`, respectively. The decoded pixels around the pointer matched direct grim for both policies. Moving the pointer changed the same number of pixels under each policy at both sampled positions, consistent with the software cursor appearing in both. Differences between app and direct captures outside the pointer area were confined to a small region of changing text at the top. `--list-targets` reported Screen, Region, Window, and Active Window.
- On isolated headless Sway 1.12 at 1920 × 1080 and 1×, with wl-clipboard 2.3.0 and no clipboard manager, `wl-paste --type image/png` retrieved a 6,232,972-byte PNG after editor Copy, launcher quick capture, and direct CLI capture exited. All decoded images matched all pixels in the direct grim fixture capture. `--list-targets` reported all four targets.
- Native labwc 0.20.3 with wlroots 0.20.2 reported only one active physical output at 1.25×. Cross-output crop and mark alignment, cancellation, and recovery after a layout change remain pending on a physical mixed-scale setup. [Earlier nested and headless tests](2026-11-24-standalone-wayland-overlay.md) cover mixed-scale region selection and cancellation.
