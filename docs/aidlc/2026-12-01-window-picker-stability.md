# Keep window picker selection and hover stable

Status: Verified

## Inception

Compositor updates replace every picker delegate and can interrupt a click. The picker also selects a window before the user acts. This change covers the window picker in launcher and CLI flows. See the [capture design](../capture.md).

### Acceptance criteria

- [x] The picker opens unselected, Capture and keyboard confirmation require selection, and arrows select from either end and remain bounded.
- [x] Window ID preserves selection across title and list updates. Removing the selected window clears selection.
- [x] Title updates preserve delegate identity, hover, scroll position, and a click in progress, including for windows with duplicate titles.

## Construction

- [x] Reconcile picker rows by ID and update only changed display roles in [the workflow](../../apps/screenshot/workflow.cpp).
- [x] Tie keyboard navigation, highlighting, and scrolling to explicit selection in [the picker](../../apps/screenshot/WindowPicker.qml).
- [x] Exercise compositor updates and picker input in [the session tests](../../tests/session_test.cpp).

## Verification and handoff

- The fake compositor regression reproduced the CLI auto-selection before the fix. The updated test covers launcher and CLI startup, title changes during one mouse press, duplicate titles, hover, and selection across window additions and removals. The launcher case also covers reopening and bounded arrow navigation.
- `task test -- -R '^(session|launcher)$'` passed both suites. The session test ran outside the sandbox because the fake compositor needs Unix sockets.
- `task qml-lint` passed.
- `task test` passed all nine suites.
- `clang-format --dry-run --Werror` passed for the four changed C++ files. `git diff --check` passed.
- On Hyprland, hovering over the Codex terminal row highlighted it. The title’s activity indicator changed while the pointer was held on the row. One release selected the row and enabled Capture. The selection remained visible after moving the pointer away.
- The regression test now iterates a const copy of the child list to avoid Qt container detachment. The final test source passed Clazy, Cppcheck, and the focused session suite.
