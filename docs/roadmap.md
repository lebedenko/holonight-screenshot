# HoloNight Screenshot — Post-v0.2.0 Roadmap

## Overview

Focus the next cycle on performance, reliability, packaging correctness and targeted usability improvements. Preserve capture semantics, annotation fidelity, saved preferences, application defaults, standalone compatibility and the current UI architecture.

M15–M20 form the recommended core of v0.3.0. M21 and M22 are independent investigations and do not automatically block release. This roadmap commits to neither a release date nor a version bump.

M22 is complete as an investigation. The standard TSan gate still fails. M16 remains a high priority for v0.3.0. Single-display testing is complete and mixed-scale checks await a second display.

## Roadmap

| Milestone | Focus | Priority | Estimated effort | Status |
|---|---|---|---|---|
| M1 | Test reliability and isolation | Critical | Small | [Complete](aidlc/2026-12-25-session-test-isolation.md) |
| M2 | Capture usability and feedback | High | Medium | [Complete](aidlc/2026-12-25-capture-usability.md) |
| M3 | Annotation editor usability | High | Medium | [Complete](aidlc/2026-12-25-annotation-editor-usability.md) |
| M4 | Canvas navigation | Medium | Medium | [Complete](aidlc/2026-12-25-canvas-navigation.md) |
| M5 | Theme compliance | High | Medium–Large | [Complete](aidlc/2026-12-26-theme-compliance.md) |
| M6 | Accessibility and interaction polish | Medium | Small–Medium | [Complete](aidlc/2026-12-26-accessibility-interaction-polish.md) |
| M7 | Window picker search and selection | High | Medium | [Complete](aidlc/2026-12-26-window-picker-search-selection.md) |
| M8 | Launcher and editor interaction states | High | Medium–Large | [Complete](aidlc/2026-12-26-launcher-editor-interaction-states.md) |
| M9 | Editor color indicators and canvas visibility | Medium | Medium | [Complete](aidlc/2026-12-26-editor-color-indicators.md) |
| M10 | Inspector border consistency | Low | Small | [Complete](aidlc/2026-12-27-inspector-borders.md) |
| M11 | Space+drag canvas panning | Low | Small | [Complete](aidlc/2026-12-27-space-pan.md) |
| M12 | Minimum-height tool rail | Low | Small | [Complete](aidlc/2026-12-27-rail-targets.md) |
| M13 | [Performance baseline](performance-v0.2.0.md) | Medium | Medium | [Complete](aidlc/2026-12-27-performance-baseline.md) |
| M14 | [Local v0.2.0 release candidate](releases/v0.2.0.md) | High | Medium | [Verified](aidlc/2026-12-27-release-candidate.md) |
| M15 | Binary Qt dependency correctness | Medium | Small | [Complete](aidlc/2026-12-28-binary-qt-dependencies.md) |
| M16 | Physical hardware qualification | High | Small–Medium | [In progress](aidlc/2027-01-01-m16-wayland.md) |
| M17 | Faster lossless PNG encoding | High | Medium | [Complete](aidlc/2026-12-31-faster-png-encoding.md) |
| M18 | Desktop acquisition profiling | High | Medium | [Complete](aidlc/2026-12-31-desktop-acquisition-profiling.md) |
| M19 | Optional CLI countdown bypass | Medium | Small | [Complete](aidlc/2026-12-31-no-countdown.md) |
| M20 | Export snapshot feedback | Medium | Small | [Complete](aidlc/2026-12-31-export-snapshot-feedback.md) |
| M21 | Incremental canvas rendering investigation | Medium | Large | [Complete](aidlc/2026-12-31-incremental-canvas.md) |
| M22 | ThreadSanitizer investigation | Medium | Medium–Large | [Complete](aidlc/2026-12-31-tsan-investigation.md) |

### M1 — Test reliability and isolation

Restore a deterministic test baseline before introducing UI changes.

- Fix the configuration test's dependency on real user state.
- Add regression coverage for remembered save directories.
- Verify the complete test suite.

**Exit criterion:** All 11 test targets pass regardless of the user's existing screenshot preferences.

### M2 — Capture usability and feedback

- Automatically open the existing diagnostic popover after capture failure.
- Preserve launcher dimensions, Capture button position and keyboard focus behavior.
- Add a contextual hint before the first region selection drag.
- Dismiss the launcher with Escape when no popup is active.
- Show the selected delay in the Capture button when nonzero.

**Exit criterion:** Users can understand capture failures, recognize the frozen region selection state and dismiss the launcher predictably. Capture timing and exported pixels remain unchanged.

### M3 — Annotation editor usability

- Support double-click editing for Text and Annotation Box.
- Offer **Edit text** in the inspector for both annotation types.
- Distinguish **Selected mark** from **Tool defaults**.
- Provide an empty-state hint when Select has no selection.
- Show **Copying…** and **Saving…** during asynchronous export.

**Exit criterion:** Editing is consistent across text annotation types, users can identify which properties they are changing, and export activity is visible. Undo, persistence and export lifecycle behavior remain intact.

### M4 — Canvas navigation

- Add Ctrl+Wheel zoom anchored to the pointer.
- Preserve the viewport center during toolbar and keyboard zoom.
- Support middle-button panning across drawing tools.
- Preserve existing Select dragging, keyboard navigation and Shift+Wheel behavior.

**Exit criterion:** Users can navigate enlarged screenshots without losing their working position or accidentally modifying annotations.

### M5 — Theme compliance

- Replace hardcoded functional colors in region selection controls, dimensions badges, handles, portal banners and color-picker chrome.
- Audit editor and launcher controls against the shared theme contract.
- Preserve annotation colors, color samples, captured image pixels and exported content.
- Verify live palette changes, standalone fallback behavior and light/dark appearance.

**Exit criterion:** Capture and screen picker chrome follow semantic theme roles with readable controls over arbitrary screenshots. The launcher, window picker and editor audit has prioritized follow-ups.

### M6 — Accessibility and interaction polish

- Correct the Obscure accessible name.
- Improve Zoom, Help and Close tooltips.
- Standardize tooltip delays.
- Standardize source-pixel unit presentation.
- Improve large-font preview navigation.
- Make valid color and font drafts easier to apply with the keyboard.
- Preserve Escape cancellation and focus restoration.

**Exit criterion:** Controls communicate their purpose consistently and remain usable at minimum window size with keyboard-only navigation.

### M7 — Window picker search and selection

- Focus search on opening, select the first match while typing and track selection by window ID during live updates.
- Keep keyboard focus distinct from hover and [accent-tinted selection](aidlc/2027-01-01-picker-contrast.md). Maintain 4.5:1 contrast for both lines at rest, on hover and on press.

**Exit criterion:** Users can find and capture a window by keyboard or pointer from the launcher or CLI. Hidden or closed windows cannot be confirmed.

### M8 — Launcher and editor interaction states

- Share accent, hover, press, disabled and keyboard focus treatments across custom controls.
- Preserve capture and editor workflows, geometry, annotation colors and standalone Qt support.

**Exit criterion:** Committed choices remain readable through hover and press at 4.5:1 text contrast. Keyboard focus remains distinct and live appearance changes preserve interaction state.

### M9 — Editor color indicators and canvas visibility

- Pair selection, text, crop and handle accents with a contrasting edge. Use two neutral tones for thirds guides.
- Preserve color samples through interaction and distinguish preset selection from keyboard focus.

**Exit criterion:** Indicators remain identifiable across schemes, accents and image content. Appearance changes preserve drafts, annotation colors and exported pixels.

## Completed follow-ups

- [Capture countdown OSD](aidlc/2026-12-26-countdown-implementation.md) passed compositor tests and physical review, including the accent outline.
- [Standalone Color Picker feedback](aidlc/2026-12-26-color-picker-feedback.md) requests a short desktop notification after copying.
- [Shared PickColor preview](aidlc/2026-12-26-color-picker-feedback.md) displays integer RGB and hex from the same rounded channels.

## Phase 1 — Release reliability

### M15 — Binary Qt dependency correctness

- Derive Arch binary package Qt dependency minimums from the build environment.
- Preserve the Qt 6.11 source-build minimum.
- Validate packaged ELF version requirements against declared dependencies.
- Extend release verification to reject incompatible package metadata.

**Exit criterion:** Generated binary packages declare compatible Qt runtime requirements. Automated release checks detect the mismatch identified in v0.2.0.

### M16 — Physical hardware qualification

The [single-display run](aidlc/2027-01-01-m16-wayland.md) recorded native Labwc interactions, GPU frame submissions and a selected-row contrast defect in the Window picker.

Complete the remaining physical Wayland checks on two adjacent outputs.

- Pointer travel in both directions across fractional and integer scales.
- Region selection, handle movement, exported crop boundaries and mark alignment across the seam.

Record compositor, GPU, display geometry, scale factors and observed behavior. Retain the [verified countdown results](aidlc/2026-12-26-countdown-implementation.md).

**Exit criterion:** Physical verification results are documented, with reproducible defects tracked separately and any unavailable configurations explicitly identified.

## Phase 2 — Capture and export performance

M17 through M22 are complete. Resume M16 when a second physical display is available.

### M17 — Faster lossless PNG encoding

The [M17 benchmark](aidlc/2026-12-31-faster-png-encoding.md) found that faster settings exceeded the size limits on flat UI captures. Copy and Save retain Qt’s default compression.

Use the [v0.2.0 performance baseline](performance-v0.2.0.md) to evaluate improvements.

- Benchmark alternative lossless PNG compression settings.
- Compare clipboard and file export independently.
- Test flat UI, source code, photographs, noisy images and mixed-scale desktops.
- Measure encoding latency, CPU time, output size and peak memory.
- Verify decoded pixels, alpha, color profiles, clipboard lifetime and snapshot isolation.
- Adopt faster settings only when measurements demonstrate a worthwhile improvement with acceptable storage and memory costs.

**Exit criterion:** Reproducible benchmarks establish the preferred encoding settings. Any implemented optimization preserves output correctness and editor responsiveness.

### M18 — Desktop acquisition profiling

The [M18 report](aidlc/2026-12-31-desktop-acquisition-profiling.md) identified Grim PNG encoding as the largest cost. It recommends testing level 0 for the temporary capture stream in a separate change.

Identify the dominant contributors to Screen and Region acquisition latency.

- Measure layout discovery, grim acquisition, PNG transport, decoding and scaling separately.
- Compare single-output, multiple-output and mixed-scale configurations.
- Include comparable raster sizes to isolate scaling overhead.
- Control compositor repaint timing and host contention.
- Evaluate improvements within the existing backend before considering replacement.

**Exit criterion:** A reproducible profiling report identifies the dominant costs and recommends evidence-backed optimizations. Cross-output pixel correctness remains verified.

Backend replacement requires a separate architectural decision.

## Phase 3 — Workflow improvements

### M19 — Optional CLI countdown bypass

The [verified CLI-only `--no-countdown` option](aidlc/2026-12-31-no-countdown.md) hides the badge for delayed captures.

```bash
holonight-screenshot --target screen \
    --delay-ms 3000 --no-countdown \
    --output screenshot.png
```

- Preserve the requested capture delay.
- Skip countdown surface creation and dismissal acknowledgement.
- Support all delayed CLI capture targets, including editor workflows.
- Treat the flag as harmless when no countdown would otherwise appear.
- Preserve existing launcher behavior and CLI defaults.
- Update CLI help, usage documentation and regression tests.

**Exit criterion:** Delayed CLI captures can run invisibly without countdown-related failure conditions. Existing behavior remains unchanged when the flag is omitted.

### M20 — Export snapshot feedback

Editor notifications now report when the committed document differs from the exported snapshot at completion. See the [M20 verification record](aidlc/2026-12-31-export-snapshot-feedback.md).

Copy notification:

> **Screenshot copied**
>
> Changes made during copying are not included.

Save notification:

> **Screenshot saved**
>
> Changes made during saving are not included.

- Compare the current committed state with the exported snapshot when export completes.
- Preserve standard notifications when the states match, including after undo.
- Preserve snapshot isolation, dirty-state tracking, automatic closing and error handling.
- Avoid additional dialogs, banners and preferences.

**Exit criterion:** Users receive accurate feedback when the copied or saved image differs from the current committed document. Existing export lifecycle tests continue to pass.

## Phase 4 — Rendering and concurrency

### M21 — Incremental canvas rendering investigation

The [M21 benchmark](performance-m21.md) found that patches and tiles reduced paint time but missed the mixed-layout drawing latency target. Keep the full-image provider.

Investigate reducing full-image recomposition during interactive editing.

- Compare transient gesture rendering and dirty-region updates.
- Begin with ordinary vector annotations.
- Measure drawing, movement and resizing across the existing benchmark layouts.
- Measure additional memory consumption.
- Verify annotation stacking, crops, transparency, color conversion, blur and redaction.
- Retain the existing full renderer as the authoritative export and correctness reference.

**Exit criterion:** A measured prototype establishes whether incremental rendering provides sufficient improvement to justify its complexity. Production adoption requires demonstrated correctness and acceptable memory consumption.

### M22 — ThreadSanitizer investigation

The [M22 investigation](aidlc/2026-12-31-tsan-investigation.md) extends the [dependency investigation](aidlc/2026-12-18-tsan-dependencies.md). It records the painter and D-Bus traces, the remaining evidence gaps and the failed standard gate. All 12 ordinary targets passed.

- Investigate unresolved painter-worker interactions.
- Investigate message storage and condition-variable diagnostics.
- Improve completion and diagnostic coverage of instrumented session tests.
- Distinguish application defects, dependency defects and instrumentation limitations.
- Correct confirmed application-level defects through separate focused changes.
- Preserve existing assertions and avoid blanket suppressions.

**Exit criterion:** Remaining diagnostics have updated evidence, classifications and reproducible follow-up steps. Complete TSan qualification is claimed only when supported by verification.

## Delivery and verification

- Start a separate [AI-DLC change record](aidlc/README.md) when work begins on each milestone.
- Run focused regression tests first. For code changes, follow with `task test` and relevant integration, sanitizer or compositor checks.
- Validate local Markdown links and run `git diff --check` for roadmap updates.

## Follow-up backlog

The [theme audit](aidlc/2026-12-26-theme-compliance.md#application-audit) records the original UI findings. M17, M18 and M21 now cover PNG encoding, desktop acquisition and canvas recomposition respectively. Low-priority follow-ups remain outside the active cycle.

### Explicitly excluded

- Renaming `HoloniightPalette`, which is the correct exported singleton.
- Changing existing default annotation colors to match presets.
- Automatically selecting a window when the picker first opens.
- Removing the editor close button.
- Introducing new UI frameworks or dependencies.
- Changes to other HoloNight repositories.
