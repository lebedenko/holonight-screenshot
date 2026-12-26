# M8 — Launcher and editor interaction states

Status: Verified

## Inception

Unify launcher, toolbar, rail, inspector and property popover feedback under the
[theme contract](../../../docs/design/theme-usage.md). Preserve layout, input,
accessibility, capture and export behavior, annotation pixels and swatch artwork.
Keep the window picker and other components out of scope.

### Acceptance criteria

- [x] Selected controls pair solid Accent with readable labels and glyphs at rest, hover and press. Normal text reaches 4.5:1.
- [x] Keyboard rings remain distinct from pointer feedback and selection. Disabled controls retain their choices without active feedback.
- [x] Live appearance and exact palette overrides work with optional HoloNight and standalone Qt. Keep focus, scroll, drafts and editing behavior.
- [x] Check light and dark Holonight and Fusion, blue, violet and bright accents at 100% and 125%, both launcher widths and both editor sizes.

## Construction

- [x] Register [InteractionSurface](../../apps/screenshot/InteractionSurface.qml) and migrate custom controls.
- [x] Extend [launcher](../../tests/launcher_test.cpp) and [session](../../tests/session_test.cpp) coverage and update the [capture design](../capture.md) and [roadmap](../roadmap.md).

## Verification and handoff

- The launcher tests measure 4.5:1 contrast for Capture, target and delay selections at rest, hover and press. They also check keyboard versus mouse focus, neutral feedback, disabled selection, independent Highlight and Accent, transparent overrides and Qt-only imports.
- Session coverage checks icons and inspector choices, busy tools, numeric editing, step clicks and bounds, popover drafts, scrolling, focus restoration and preview rings. Crop mode immediately makes the document busy. Its disabled treatment takes precedence while selection remains in the model.
- Inspected synthetic Qt Quick renders from a temporary harness. Generated both launcher widths (460 and 400) and editor sizes (760 × 520 and 1080 × 700) across light and dark Holonight and standalone Fusion, blue, violet and yellow at 100% and 125%. Fusion used isolated Qt imports and explicit palettes. Checked segmented corners, selection, hover, press, glyph contrast and keyboard rings. Bound Close and Help icon ink to ButtonText after observing low contrast in light Fusion. Kept native action backgrounds.
- Exercised both styles at both scales on a temporary headless Sway display with synthetic content. Switched from dark blue to light violet at 125% with the font popover open using isolated appearance settings. The selected tool, badge shape, font family and list focus remained visible. Verified a single keyboard ring around the font list after removing duplicate delegate focus.
- Fusion's native spin-box padding left its text input over the minus target. Excluding the step targets from hit testing preserves text geometry. Both step directions and boundary checks passed in Fusion at both scales.
- Extra Fusion runs of `editorInspectorSynchronizesVisualAndPreciseControls` fail the final one-line assertion for the Annotation Box heading. Reproduced the same two-line title at both scales with M7's unchanged QML and session test from `906d094`. Title layout is outside M8. The separate Fusion sidebar and font draft tests passed at 125%.
- `task test -- -R '^(launcher|session)$'` passed both suites and `task test` passed all 11 suites after the Fusion hit area change.
- `task qml-lint`, `task format-check` and `git diff --check` passed. The sandbox denied local socket creation, so the Wayland and D-Bus tests used approved socket access.

The reviewer confirmed that all M8 manual checks passed on a physical desktop.
