# HoloNight Screenshot — Quality and UX Roadmap

## Overview

Improve reliability, capture usability, annotation workflows and visual consistency through nine independently deliverable milestones. Preserve existing capture semantics, annotation colors, saved preferences and standalone compatibility.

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
- Keep keyboard focus distinct from hover and solid accent selection. Maintain 4.5:1 contrast for both lines through hover and press.

**Exit criterion:** Users can find and capture a window by keyboard or pointer from the launcher or CLI. Hidden or closed windows cannot be confirmed.

### M8 — Launcher and editor interaction states

- Share accent, hover, press, disabled and keyboard focus treatments across custom controls.
- Preserve capture and editor workflows, geometry, annotation colors and standalone Qt support.

**Exit criterion:** Committed choices remain readable through hover and press at 4.5:1 text contrast. Keyboard focus remains distinct and live appearance changes preserve interaction state.

### M9 — Editor color indicators and canvas visibility

- Pair selection, text, crop and handle accents with a contrasting edge. Use two neutral tones for thirds guides.
- Preserve color samples through interaction and distinguish preset selection from keyboard focus.

**Exit criterion:** Indicators remain identifiable across schemes, accents and image content. Appearance changes preserve drafts, annotation colors and exported pixels.

## Follow-up backlog

These items remain separate from the nine committed milestones until their value or technical feasibility is established.

| Follow-up | Priority | Decision |
|---|---|---|
| Capture countdown OSD | Medium | [Investigation results](aidlc/2026-11-24-countdown-osd.md) favor native layer shell for Window and Active Window. Keep Screen and Area delays invisible until explicit unmap and deadline handling pass physical verification. |
| Standalone color picker success feedback | Medium | Evaluate desktop notifications and their impact on repeated sampling. |
| Color picker RGB representation | Low | Evaluate displaying conventional 0–255 integer values. |
| Space+drag canvas panning | Low | Reassess after middle-button panning ships. |
| Minimum-height tool rail | Low | Measure actual target sizes and usability before redesigning. |
| Launcher maximization | Low | Review compositor-specific behavior before imposing size restrictions. |
| Checkerboard rendering optimization | Low | Require profiling evidence before implementation. |
| Inspector border consistency | Low | Align separators, field borders and focus indications across the inspector and property popovers. |

### Explicitly excluded

- Renaming `HoloniightPalette`, which is the correct exported singleton.
- Changing existing default annotation colors to match presets.
- Automatically selecting a window when the picker first opens.
- Removing the editor close button.
- Introducing new UI frameworks or dependencies.
- Changes to other HoloNight repositories.
