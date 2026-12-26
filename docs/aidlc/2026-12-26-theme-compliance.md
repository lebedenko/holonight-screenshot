# M5 — Capture theme compliance

Status: Verified

## Inception

Apply the [theme contract](../../../docs/design/theme-usage.md) to region and screen picker chrome.
Audit the other application controls without changing them. Keep geometry, input, timing,
annotation defaults, samples and exports intact.

### Acceptance criteria

- [x] Live semantic surfaces, borders, interaction states, scrim and dual-tone indicators work in light and dark schemes.
- [x] Normal selected text reaches 4.5:1. Check explicit palette overrides separately, including transparent roles.
- [x] Standalone Qt and Fusion work without HoloNight.
- [x] Palette and accent changes preserve actions, selection, pointer, sample, annotation and crop pixels.
- [x] Launcher, picker and editor findings have prioritized follow-ups.
- [x] All 11 targets pass and live compositor checks are recorded.

## Construction

- [x] Bind optional theme roles and paint updates in the capture overlay.
- [x] Migrate selection, portal and sample chrome.
- [x] Extend preview and overlay tests and document audit results.

[CaptureTheme.qml](../../src/capture/CaptureTheme.qml) loads Core optionally. The
[preview](../../src/capture/RegionPreview.qml) binds paint roles and requests an
[overlay](../../src/capture/region_overlay.cpp) repaint without changing capture state.
The installed Core returned a zero-alpha scrim. The fallback uses the Qt shadow
and respects a transparent shadow. For an independent accent without an on-primary
pair, relative luminance selects the higher-contrast black or white edge.

### Application audit

The [roadmap](../roadmap.md#follow-up-backlog) tracks these findings. No application
controls outside the capture overlay changed.

| Surface in [apps/screenshot](../../apps/screenshot) | Finding and priority |
|---|---|
| Launcher.qml | High. Local tints adjust filled and neutral buttons. Focus shares Highlight or HighlightedText. |
| WindowPicker.qml | High. A translucent accent and outline mark the committed row. Hover and secondary text use local alpha. Pair the entire row with its fill and separate the keyboard cursor. |
| Editor.qml and EditorToolRail.qml | High. Toolbar and rail derive feedback from local tints and reuse Highlight for focus. Rail opacity treats disabled selections differently from other disabled tools. |
| EditorProperties.qml and EditorPropertyPopover.qml | High for checked and focus states sharing Highlight. Low for inconsistent separator alpha and field borders. |
| EditorCanvas.qml | Medium. Handles and guides use the highlight pair and translucent guides over arbitrary pixels. Check edge visibility. Retain annotation ink and callout text as image content. |
| EditorColorDialog.qml and EditorColorProperty.qml | Medium. A brightness threshold switches the marker color and translucent preset borders reduce contrast. Preserve color gradients and transparency previews. |
| EditorFontDialog.qml | Standard palette text, bases and borders. No additional violation confirmed. |

## Verification and handoff

- `task test -- -R '^(region|region-preview|region-overlay|color-picker)$'` passed 4/4 with local D-Bus sockets enabled.
- [Preview tests](../../tests/region_preview_test.cpp) restricted imports to Qt, switched light and dark palettes and checked transparent overrides, independent Accent and Highlight, pointer position, magnifier pixels and sample text.
- [Overlay tests](../../tests/region_overlay_test.cpp) checked rendered edges over black, white, magenta and checkerboard content, unchanged action placement, confirmed crops and annotated pixels.
- Live Wayland verification used an isolated headless Sway compositor with two adjacent 800 × 600 logical outputs at 125% and 100%. Ran `region-overlay-test liveOverlayPalette` with Holonight and Fusion, restricting Fusion to Qt modules via a temporary qt.conf. Both passed with an open spanning selection and live palette changes. The frame and annotation were synthetic. No physical monitor settings changed.
- Ran `region-preview-test selectedTextContrast` with Holonight on Wayland. The installed style's selected Area button passed 4.5:1 at rest, hover and press. This style-specific check skips under Basic. Fusion passed `region-preview-test standalonePalette`.
- `task qml-lint`, `task format-check` and `git diff --check` passed. `task test` passed all 11 targets.
