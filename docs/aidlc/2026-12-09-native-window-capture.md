# Native Wayland Window capture

Status: Implemented

## Inception

Replace explicit Window capture in the launcher and CLI with foreign-toplevel image copy capture to address the reported Ghostty capture failures on labwc. Preserve the picker, hide barrier, delay, editor and export flows. Keep Screen, Region, and Active Window on their existing Grim paths. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Window availability depends on the foreign-toplevel list, image source, image copy and shared memory globals. Window works with missing or older grim.
- [x] The Wayland fixture verifies dimensions and colors for odd-width 24-bit and 32-bit buffers, cursor policy, window removal, cancellation, rejection and the 15-second deadline.
- [x] Exercise labwc editor and direct output without grim, using Ghostty windows and a Chrome control. Smoke-test Window capture on Sway and Hyprland.
- [ ] Reproduce the three original Ghostty windows from the report on labwc.
- [x] Run the focused tests and `task test` on the final change.

## Construction

- [x] Bind native capture globals and route explicit Window requests through a one-shot provider using the live handle from [CaptureSession](../../src/capture/capture_session.cpp).
- [x] Convert shared-memory pixels to an upright image-local frame. Apply the latest complete constraint batch before requesting the frame so a compositor can update the window size during negotiation.
- [x] Extend the [Wayland fixture](../../tests/session_test.cpp) and update the [capture design](../capture.md) and [support matrix](../../README.md#wayland-support).

## Verification and handoff

- The focused capture, grim, and session suites passed with Unix sockets enabled. The final focused frame cases passed for odd-width RGB and BGR, a superseding constraint batch, and rotated XRGB32. The final `task test` run passed all 10 suites.
- On isolated headless labwc 0.20.3 with wlroots 0.20.2, three newly launched Ghostty windows captured at 794 × 529, 804 × 529, and 814 × 529. The first two used direct PNG output. The third opened in the editor and wrote the PNG on Save. Chrome served as the 1050 × 700 direct-output control. All four PNGs decoded and contained nonuniform image data. An empty `PATH` yielded `["window"]` and was used for all four captures.
- Headless Sway 1.12 and nested Hyprland 0.57.2 produced 960 × 666 and 1238 × 678 Window PNGs with an empty `PATH`.
- The approved plan did not include the original report’s window configurations. Reproduction of those exact three Ghostty windows remains pending.
