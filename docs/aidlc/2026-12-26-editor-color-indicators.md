# M9 — Editor color indicators and canvas visibility

Status: Verified

## Inception

Keep editor selection, guides and color samples legible across changing chrome
and arbitrary image pixels. Preserve layout, input, annotations and exports.
Leave pickers outside the editor, inspector separators and heading layout alone.

### Acceptance criteria

- [x] Accent and contrasting edges identify selection, crop, text and endpoints. Handles stay 8 × 8 and guides follow the image or crop at every zoom.
- [x] The 12 × 12 marker has two contrasting rings. Samples retain RGBA, opaque preset checks reach 4.5:1 and focus, press, hover and disabled feedback remain distinct.
- [x] Live palette changes preserve selections, viewport, drafts, focus, recent colors and rendered pixels. Standalone Qt and transparent overrides work.
- [x] Exercise both styles, schemes, three accents, both editor sizes and scales, Fit, 12.5%, 100% and 400% with synthetic content.

## Construction

- [x] Smooth swatch edges at 100% and 125% without changing sample colors, dimensions or input targets.
- [x] Register [EditorIndicatorPalette](../../apps/screenshot/EditorIndicatorPalette.qml) and update the [canvas](../../apps/screenshot/EditorCanvas.qml), [color dialog](../../apps/screenshot/EditorColorDialog.qml) and [inspector](../../apps/screenshot/EditorColorProperty.qml).
- [x] Extend [session](../../tests/session_test.cpp) and [editor](../../tests/editor_test.cpp) tests and update the [design](../capture.md) and [roadmap](../roadmap.md).

## Verification and handoff

- `task test -- -R '^(editor|session)$'` passed both suites. `task test` passed all 11 suites. The sandbox blocked the session fixtures' local sockets, so the integration tests used approved socket access.
- `task qml-lint`, `task format-check` and `git diff --check` passed.
- The rendered tests use the window device pixel ratio because software grabs can report 1 at 125%. They check both outline tones, guide placement and pixels, handle size and color across zoom, HSV rings and centers, preset contrast, disabled and keyboard states, transparent Accent and draft and recent RGBA. Document tests compare translucent image pixels before and during selection and pending crop.
- Generated synthetic editor renders with a temporary session harness at 760 × 520 and 1080 × 700, dark and light, blue, violet and yellow, 100% and 125%, Fit, 12.5%, 100% and 400%. Reviewed representative renders over black, white, gray, saturated and accent-matched bands, checkerboard and fine detail. The contrast edge sits inside the outline to survive clipping. The native hue and opacity handles remained legible.
- Holonight passed both focused indicator tests at both scales. A live switch from dark blue to light violet at 125% with the color dialog open preserved focus, draft, selection and rendered document pixels.
- Standalone Fusion passed both focused indicator tests at both scales with only Qt imports available. The visual harness supplied explicit palettes. The separate inspector test still reports two Annotation Box heading lines instead of one at both scales, matching the [M8 baseline](2026-12-26-launcher-editor-interaction-states.md). Heading layout remains out of scope.
- Headless Sway with software rendering passed the synthetic editor workflow in both styles at 100% and 125% with light violet. Inspected selected and disabled presets, keyboard focus and the open dialog.

### Swatch edge follow-up

Review identified a jagged outer ring at fractional scale. Replaced the two
one-pixel strokes with one continuous two-pixel border on the sample itself.
The opaque border blends the semantic boundary and its contrast color. Explicit
translucent and transparent borders keep their alpha. Sample colors, preset
dimensions, selection and keyboard focus artwork are unchanged.

Compared light and dark Holonight and standalone Fusion renders at 100% and
125%. The ring is continuous around the circular presets and field samples.
Both focused indicator tests passed in each style and scale.

### Preset hover follow-up

- [x] Center a circular hover surface on each fill and stroke preset while retaining the full button hit area. Check both rows at 100% and 125%.

The preset button can stretch wider than its height. Its interaction surface
now uses the shorter side for both dimensions. The session test checks the
diameter, radius and center of both preset rows. It passed under Holonight and
standalone Fusion at 100% and 125%. Inspected rendered cyan stroke and yellow
fill hover states at both scales. QML lint, formatting and diff checks passed.
After an interrupted serial run, `task test -- -j 3` passed all 11 suites.

The reviewer confirmed all checks passed after the hover fix.
