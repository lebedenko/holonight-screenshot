# M2 — Capture usability and feedback

Status: Verified

## Inception

Make failures visible, show the configured delay and explain frozen region selection.
Keep [capture](../capture.md) scheduling, preferences, providers and exported pixels unchanged.

### Acceptance criteria

- [x] Visible, hidden and repeated failures open readable details without moving controls.
      Escape restores retry or warning focus, then closes the launcher on a separate press.
- [x] Delay labels and accessible names reflect all four presets. Return and keypad Enter
      forward the original delay. Picker cancellation stays independent.
- [x] Each launcher and CLI output shows a noninteractive, palette-aware hint until press.
      Empty attempts restore it. Valid crops, portal flows and color picking exclude it.
- [x] Verify timing, cancellation and clean output on controlled Wayland displays including fractional scaling.

## Construction

- [x] Update [launcher](../../apps/screenshot/Launcher.qml) and [tests](../../tests/launcher_test.cpp).
- [x] Connect [overlay](../../src/capture/region_overlay.cpp) to [preview](../../src/capture/RegionPreview.qml)
      and extend [preview](../../tests/region_preview_test.cpp) and [overlay](../../tests/region_overlay_test.cpp) tests.
- [x] Update capture design and launcher instructions.

## Verification and handoff

- Built the dev targets `launcher-test`, `region-preview-test` and `region-overlay-test`.
  All three passed with `ctest --preset dev -R '^(launcher|region-preview|region-overlay)$'`.
- With local sockets enabled, `task test -- -R '^session$'` passed and `task test` passed all 11 targets.
- `task qml-lint`, `task format-check` and `git diff --check` passed.

### Live Wayland

Used headless Sway with isolated home, state, configuration and runtime directories,
Fusion, software rendering and two 960 × 720 outputs at 125% scale.

- A controlled Grim failure opened readable details. Escape dismissed them, Return
  retried the same failure and two separate Escape presses dismissed and exited.
  Sway tiling initially forced a 768-unit window. With floating enabled, both the
  400 and 460 width diagnostic tests passed on Wayland.
- A restored 3-second Screen delay reached Grim 3.02 seconds after Return.
  The desktop during the wait and the clipboard PNG both matched the clean
  1920 × 720 desktop pixel for pixel.
- Launcher and CLI hints matched across white and black desktops. A virtual
  pointer press hid both hints before motion. The 400 × 250 cross-output CLI
  export matched the corresponding source pixels exactly. Escape canceled
  launcher region selection.
- The preview test also passed on Wayland with live tooltip palette overrides
  using standard Qt controls. No optional HoloNight styling was required.

No pending checks.
