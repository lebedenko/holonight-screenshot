# Investigate a capture countdown OSD

Status: Verified

The [completed implementation](2026-12-26-countdown-implementation.md) records integrated tests and the user’s physical review, including the accent outline. The recommendations and limitations below describe the original investigation.

## Inception

Evaluate whether a capture countdown can stay visible to the user and reliably stay out of captured pixels. Use the [capture design](../capture.md) to identify the supported capture paths and their timing.

### Acceptance criteria

- Classify launcher and CLI paths on labwc, Sway and Hyprland from live pixel comparisons with visible controls. Include the full pre-crop Area frame.
- Compare native shared memory and Qt Quick overlays, focus, output routing and deadline behavior without changing production code.
- Screen seven dismissal leads and require 100 repeated trials per promising compositor and backend including load. Distinguish measured results from protocol guarantees.
- Recommend a rollout boundary, dependencies, failure policy and further verification. Keep experiments under ignored build directories.

## Construction

- [x] Evaluate compositor and capture protocol options.
- [x] Prototype viable mechanisms and compare live visibility with the captured images.
- [x] Exercise timing, interaction, scaling and failure cases.
- [x] Record results and update the roadmap.

## Verification and handoff

### Decision

Prototype a **single native Wayland countdown** in the next milestone. Start with Window and Active Window, where the capture source itself isolates the target. Gate Screen and Area separately. Keep the invisible delay on unqualified systems. No production behavior changes in this review.

| Capture source and entry point | labwc | Sway | Hyprland |
|---|---|---|---|
| Screen, launcher and CLI | Conditional | Conditional | Conditional |
| Area, launcher and CLI, full frozen desktop | Conditional | Conditional | Conditional |
| Window, launcher and CLI picker | Supported | Supported | Supported |
| Active Window, CLI only | Unsupported | Supported | Supported |

These are exclusion results for the builds below. **Supported** requires a working foreign-toplevel image source. The [image source protocol](https://wayland.app/protocols/ext-image-capture-source-v1) targets one toplevel. A separate layer surface is outside it, even while visible. labwc lacks the app's active-window lookup. **Conditional** requires the tested native unmap sequence, a qualified compositor/backend and timely acknowledgement. Other versions, physical scanout and untested rendering paths are **unverified**. Do not enable desktop countdowns by compositor name alone.

The output source can include every visible layer. None of the three registries exposed a common way for this client to request its own exclusion. Layer, input region, namespace and keyboard mode do not confer capture protection. The [layer-shell protocol](https://wayland.app/protocols/wlr-layer-shell-unstable-v1) allows a null buffer to unmap the surface. Commit it, retain the role and surface through acquisition, and order the later capture request after a display sync. This removes the live content before the backend samples the scene. Sync establishes processing order only. A compositor may still draw a cached snapshot.

### Live evidence, 2026-12-26

Component at `fd1484c`, existing `build/dev` executable. labwc 0.20.3 (wlroots 0.20.3) and Sway 1.12 used headless pixman at 1280×720 and 800×600 respectively. Hyprland 0.57.2 (Aquamarine 0.16.0) ran nested in a separate headless GLES2 labwc at 1280×720, 60 Hz. Qt 6.12.1, software Qt Quick, LayerShellQt 6.8.4, Wayland client 1.26.0, wayland-protocols 1.50, grim 1.5.0 and wl-clipboard 2.3.0. All advertised image copy, output and foreign-toplevel sources, SHM and presentation v2. Layer shell was v4 on labwc and v5 elsewhere.

**Dismissal sweep.** One visible control and one post-sync desktop grab per renderer, compositor and lead at 0, 16, 33, 50, 100, 150 and 250 ms. Zero means request as soon as sync returns. All controls changed the expected top-center rectangle. The native null commit matched all 21 references. Qt Quick hide matched all 14 labwc/Sway references and failed all seven animated Hyprland cases. At (604,30) the red channel of the fading stripe fell from 155 at zero lead to 57 at 250 ms. The residue covered the OSD bounds. Waiting a fixed quarter second is unsafe.

On nested Hyprland, compare the parent and child outputs with the layer visible. The namespace rule `no_screen_share = true` still left the overlay in grim. With `no_anim = true` on that namespace or animations disabled globally, one immediate Qt grab each was clean. Neither rule is a portable prerequisite. The launcher's existing PID-specific animation suppression applies to a different window role.

**Repetitions.** For each compositor, 104 independent native cycles at zero lead, half with cursor excluded and half with cursor included plus a concurrent loop of five grim grabs per cycle. Compare within the same cursor policy. Every visible desktop control differed within the expected bounds. Every post-sync desktop matched, and all 104 overlapping `grim -T` captures per compositor matched the selected fixture while the countdown remained visible. In a separate 104 picker runs per compositor, the app's native Window PNG matched the no-overlay window reference every time. Half used cursor inclusion and a background loop of 15 grabs. These counts cover acquisition backends, not every UI combination. One earlier Hyprland `grim -T` invocation crashed before the comparison. An immediate zero-delay Hyprland Window baseline also returned a rejected frame during tiling changes. Neither counts as a clean result. The successful Hyprland Window series used a floating picker and stable target geometry.

| Native zero-lead runs | Unmap to sync median / max, ms | grim launch to decoded desktop median / max, ms |
|---|---:|---:|
| labwc | 0.19 / 0.56 | 37.89 / 68.38 |
| Sway | 0.18 / 0.23 | 27.90 / 61.02 |
| Hyprland | 0.58 / 2.67 | 33.16 / 70.58 |

**Timing.** Separate 3 s monotonic replay, in ms from starting the native process. Presentation timestamps come from the compositor. The last column is the acquired frame's protocol timestamp. The scheduled request launches grim and includes neither layout probing nor the app's export time.

| Compositor | Presented 3 / 2 / 1 | Hide sent / acknowledged | grim launched | Frame timestamp |
|---|---:|---:|---:|---:|
| labwc | 8.63 / 1000.83 / 2000.26 | 2984.14 / 2984.65 | 3000.13 | 3007.68 |
| Sway | 8.63 / 1000.79 / 2000.30 | 2984.13 / 2984.69 | 3000.10 | 3007.85 |
| Hyprland | 36.18 / 1002.67 / 2003.10 | 2984.15 / 2986.41 | 3000.14 | 3022.28 |

At zero lead, waiting for acknowledgement moved launch to 3000.31, 3000.57 and 3001.61 ms respectively. **16 ms is the shortest tested positive budget** that leaves time for sync before expiry. It is not a universal frame bound. The last known visible update is 1. [Presentation feedback](https://wayland.app/protocols/presentation-time) did not timestamp its disappearance. Hyprland discarded hide feedback and neither wlroots session delivered a hide presentation in the 150 ms probe. Exact last scanout remains unknown.

From Return press to null attach in launcher Screen traces took 0.25 / 0.26 / 13.20 ms (labwc / Sway / Hyprland). The corresponding picker times were 0.49 / 0.10 / 0.10 ms. In the picker traces the frame request followed the final hide callback by 353.40 / 353.37 / 520.92 ms for 350 / 350 / 520 ms delays. Ready followed request by 1.74 / 2.06 / 12.98 ms. These measure requests and callbacks separately from physical visibility. The independent overlay driver approximated the start of the app timer. Only an integrated prototype can verify exact deadline coupling.

The 16 ms series repeated the same 52 idle and 52 loaded desktop and `grim -T` comparisons on each compositor. All 312 controls were visible and all 312 desktop and 312 toplevel results matched. Maximum acknowledgement times were 0.23 / 0.26 / 1.27 ms. In a separate Hyprland teardown probe, exiting while still mapped left a full 80×48 region of differences. Exiting after null attach, commit and acknowledgement gave a clean frame. Dispose of the layer only after explicit unmap.

### Reproduction and coverage

Experiments are local to ignored `build/osd/`. The helpers are disposable, so the following describes how to reconstruct the checks.

1. Use separate private homes, state and mode-0700 runtime directories. Unset inherited display and IPC variables. Start `sway -c CONFIG` or `labwc -C CONFIG_DIR` with `WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_RENDERER=pixman`. Use two outputs for the mixed case. For nested Hyprland set `WAYLAND_DISPLAY` to the GLES2 labwc socket and `AQ_BACKENDS=wayland`, with a short private runtime path. Verify `wayland-info`, `--list-targets`, scale and monitor positions. Float the picker, keep the fixture out of exclusive fullscreen on Sway and allow tiling transitions to settle.
2. Show a static Qt Quick window with a #24465a background and centered white text. Resolve its identifier from the foreign-toplevel list. Create one top-anchored overlay, 80×48 logical units, top margin 16, exclusive zone −1, keyboard mode none and empty input region. Draw a white numeral on #12171f with a 12-unit magenta stripe. Use Cairo over ARGB8888 SHM for the native probe. For Qt use QQuickView, LayerShellQt, transparent input and no activation. The test stripe is instrumentation only.
3. Save a baseline using `grim -l 1 -` and another using `grim -l 1 -T ID -`. Map the OSD, acknowledge configure and capture both again while visible. For native, attach NULL and commit. For Qt, hide. Round-trip on the owning display in the harness. Launch grim at the later of acknowledgement and the chosen lead from hide. Decode RGB with Pillow and require an empty `ImageChops.difference(...).getbbox()` over the entire frame. Repeat with `-c` and rendering load. Log monotonic times, `WAYLAND_DEBUG=1`, presentation feedback and image-copy ready events. A nonempty control is essential even when the target image never changes.
4. Drive the unmodified app with wtype and a virtual pointer. For Window use Down and Return, then show the layer during the delay through PNG completion. For desktop smoke tests run the overlay as a sidecar with about 60 ms lead from the estimated deadline. Tee grim's PNG stream before Area selection, drag (150,150) to (400,360), then confirm with Return. Compare the crop separately. Read clipboard PNGs via `wl-paste -t image/png` and use Ctrl+C in the unedited editor. Keep all generated files and settings in the isolated session.

**Application results.** CLI Screen PNGs matched at 0, 1, 100, 250, 500, 999, 1000, 1500, 3000, 5000 and 10000 ms on all three. Skip the sidecar below 500 ms. Screen clipboard, Window picker PNG and launcher Window clipboard, CLI Active Window PNG where available, and the final CLI and launcher Area full frames and 250×210 crops matched. Editor Copy matched on both entry points for all three after retrying missed virtual keystrokes. The first Hyprland drag started at (−1,−1) and yielded the correct 400×360 origin crop. Establish pointer position before pressing. One Hyprland launcher Screen clipboard run and early editor/Area runs had wider desktop differences during window changes. Their cause was not isolated. Keep that clipboard case unverified. A stable reference matters even when no stripe is apparent.

**Interaction and routing.** Both renderers passed clicks to a Qt widget and left a stationary tooltip visible until click. No focus transition coincided with mapping. One labwc fixture was already inactive. Menus stayed open for both on labwc/Sway and for native on Hyprland. The Hyprland Qt menu fixture did not establish an open baseline. Changing focus during Active Window delay selected the new full-screen widget on Sway and Hyprland. The latter differed from a second grab in the tooltip bounds. Closing the selected target during delay failed without a PNG on all three.

At 100%, 125%, 150% and 200% native single-output spot checks were clean. Hyprland rounded 1280×720 at 150% to 160% with unrelated differences outside the layer. Retest at 1200×720 confirmed 150%. On mixed 1×/1.5× pairs, compositor choice and explicit output binding placed the layer on only one monitor, and switching the binding moved it to the other. Disabling the bound output produced a layer close on Sway but no equivalent immediate close in the labwc probe. Watch output lifetime independently.

### Implementation boundary

- Extend [Workflow](../../apps/screenshot/workflow.cpp) to retain the confirming output before hiding. Start after the existing hide barrier and Hyprland launcher acknowledgement. Use the picker's output for Window, including CLI. Pass a null output for direct CLI. If a specifically chosen output disappears, suppress the OSD instead of moving it.
- Give [CaptureController](../../src/capture/capture_controller.cpp) one monotonic deadline. Keep its precise acquisition timer independent. For delays ≥500 ms, show only if setup leaves useful time. Compute `ceil(remaining_ms / 1000)` with wide arithmetic, schedule absolute boundaries, skip late ticks and never draw zero. The 500 ms threshold is a UX proposal. Preserve the zero-delay path without discovery or allocation for the OSD.
- Ask [CaptureSession](../../src/capture/capture_session.cpp) for an optional private layer helper. Reuse Qt dispatch for GUI and the existing socket notifiers for QCoreApplication. Use asynchronous sync, never a blocking round-trip in production. Start unmap at deadline minus 16 ms. If desktop removal is uncertain at expiry, fail before acquisition with no editor, clipboard or file output. Do not extend the timer. Keep the selected Window ID and resolve Active Window focus at expiry.
- Before mapping, missing protocols, unsupported environments, insufficient time or recoverable allocation/configure failure mean invisible delay. After mapping, a lost output, unexpected dismissal or late callback must invalidate pending draws and require confirmed removal for desktop capture. Cancel timers and callbacks on cancellation. Abort on connection loss. Keep buffers until release and ignore stale callbacks after teardown. Fault-inject these paths before release.
- Native process launch to first show acknowledgement was roughly 8–11 ms versus 30–42 ms for Qt in the sweep. These include process startup and exclude any guarantee of presentation. Qt offers theme inheritance, text layout and scaling via the existing [region overlay](../../src/capture/region_overlay.cpp) stack. Native needs explicit theme colors, digit rendering and scale-aware buffers with viewporter/fractional-scale where available. It avoids two implementations and preserves GUI-free Screen and Active Window. Use existing Wayland client and scanner support, add reviewed layer-shell XML generation with licensing and packaging checks. Prefer small scalable digits over adding Cairo to production. Resolve theme tokens for GUI and provide a tested high-contrast fallback without initializing a GUI in CLI.
- Estimate 6–9 engineering days for native rendering and packaging (2–3), lifecycle and failure handling (2–3), and automated compositor coverage (2–3), plus physical qualification. Verify hardware cursors, GPU/direct scanout, refresh rates, mixed DPI hotplug, custom animations, prolonged load, actual launcher/picker output handoff and menu/tooltip behavior on physical desktops before widening support.

**Checks.** `ctest --test-dir build/dev -R '^(capture|session)$' --output-on-failure` passed both existing suites with socket access after the sandbox blocked the session fixture. These cover existing cancellation, discovery and target loss. No production code or tests changed. `git diff --check` passed.
