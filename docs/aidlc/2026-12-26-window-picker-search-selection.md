# M7 — Window picker search and selection

Status: Verified

## Inception

Make the shared launcher and CLI [window picker](../capture.md) searchable and its committed selection readable. Preserve capture semantics, dimensions, standalone Qt support and the existing icon provider. Launcher and editor styling remain out of scope.

### Acceptance criteria

- [x] Trimmed case-insensitive title and application search preserves order, distinguishes empty states and resets on reopen.
- [x] Only selected, visible, live IDs can be captured. Matching metadata updates preserve selection and in-progress clicks.
- [x] Search-first focus, search shortcuts, bounded arrows, list J/K, Tab traversal, Enter and two-stage Escape work in both flows.
- [x] Selected title and subtitle reach 4.5:1 at rest, hover and press. Keyboard focus remains distinct from selection and hover.
- [x] Verify live appearance, scrolling, long titles, missing icons and fixed chrome at default and minimum sizes in light and dark Holonight and standalone Fusion at 100% and 125%.

## Construction

- [x] Follow-up requested after review. Focus search on open with no selection. Select the first match on each nonblank edit, keep typing focus and support immediate Enter or arrow navigation before Enter. Clearing the query clears selection. Live updates alone never select a new window.
- [x] Filter the incremental source model and validate visible IDs in [Workflow](../../apps/screenshot/workflow.cpp).
- [x] Update [WindowPicker.qml](../../apps/screenshot/WindowPicker.qml) and extend [launcher](../../tests/launcher_test.cpp) and [session](../../tests/session_test.cpp) tests.
- [x] Update the roadmap, capture design and user guide.

## Verification and handoff

- After the search-focus change, `pickerTypingCapture` verified the compositor received the first ID after typing and pressing Enter, and the second after typing, Down and Enter, in both launcher and CLI flows. The focused session cases also passed under Fusion. The launcher picker tests passed under Basic, Fusion and Holonight.

- `task test -- -R '^(launcher|session)$'` passed both suites. The sandbox blocked the initial Wayland socket pair. The rerun with socket access used the in-process compositor.
- `task qml-lint`, `task format-check` and `git diff --check` passed.
- `task test` passed all 11 suites.
- The session picker cases passed separately with Holonight and Fusion at 100% and 125%. Coverage includes duplicate titles with distinct IDs, Unicode, live metadata, pointer continuity, closing and hiding selections, launcher return and CLI exit 2.
- The launcher contrast test checked the actual title and subtitle against the selected fill at rest, hover and press. It passed with Basic, Fusion and Holonight, including isolated light and dark Holonight configurations with blue and violet at both scales.
- Inspected offscreen Qt Quick renders with a synthetic 12-window list at 460 × 380 and 400 × 260, light and dark Holonight and Fusion, 100% and 125%. Checked fixed chrome, scrolling to a later result, missing icons, long titles, empty results and the contrasting keyboard ring. Live Holonight scheme and accent changes retained the query, selection, focus indication and scroll position. Fusion followed the changed accent.

The user completed manual verification of the updated window picker and reported no issues.
