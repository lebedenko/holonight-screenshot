# Collapse the editor tool settings sidebar

Status: Verified

## Inception

Let the canvas reclaim the sidebar width in the standalone editor. See the [editor usage](../../README.md).

### Acceptance criteria

- A keyboard-accessible toggle before Copy describes the available action.
- Collapsing removes the sidebar from layout and tab navigation while preserving tool defaults and selection properties. Tool and selection changes respect the chosen visibility.
- The editor starts expanded on first use and restores the saved choice from editor.ini. Window size is preserved.

## Construction

- [x] Persist visibility in [Workflow](../../apps/screenshot/workflow.cpp) and add the toolbar toggle in [Editor.qml](../../apps/screenshot/Editor.qml).
- [x] Update usage and cover layout, keyboard access, property context, and persistence in the [session tests](../../tests/session_test.cpp).

## Verification and handoff

- `task test -- -R '^(editor|session)$'` passed with the offscreen Qt platform and the mock Wayland session. The sidebar test uses keyboard navigation and activation, checks reclaimed viewport width and stable window size, checks current-tool and selected-mark values, and opens a fresh workflow to check the saved visibility.
- `task test` passed all 10 CTest suites. `task qml-lint` passed with zero warnings.
- Release qualification, performance profiling, and README screenshots are deferred by the approved plan.
