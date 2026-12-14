# One region shortcut for quick copy and annotation

Status: Verified

## Inception

Let users bind `holonight-screenshot --region` once and choose an action after selecting a crop. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Bare CLI Area selection offers Copy, Open in editor, and Cancel. Enter copies and exits, and Shift+Enter opens the crop without exporting it. Both Enter keys work.
- [x] Launcher and explicit CLI output or editor flows use Capture and Cancel, and ignore Shift+Enter. Esc cancels all flows.
- [x] The CLI action strip wraps on narrow outputs. Confirmation is guarded during a drag and while a layout check is pending.

## Construction

- [x] Extend the [region overlay](../../src/capture/region_overlay.cpp) and route its editor action through the [capture workflow](../../apps/screenshot/workflow.cpp).
- [x] Add [focused overlay tests](../../tests/region_overlay_test.cpp) and document the shortcut in the [CLI guide](../USAGE.md#command-line).

## Verification and handoff

- `task test -- -R '^region-(overlay|preview)$'` passed both focused targets. The overlay cases cover Return and keypad Enter with and without Shift, Copy and Open in editor clicks, single-action visibility, wrapping at 180 logical pixels, and guards during a drag and pending confirmation.
- `task test` passed all 10 targets. The session tests needed permission to bind private Wayland sockets outside the sandbox.
- `task qml-lint` passed.
- `bash scripts/ci/integration.sh` staged the release build locally, passed all 8 installed-consumer tests, verified CLI help, and resolved the installed color picker dependencies.
- Headless Sway with one 640 × 480 output at 1× verified the staged executable. Enter copied a 120 × 80 crop and exited. Shift+Enter opened the same size crop with a sentinel clipboard value preserved until Copy. Escape exited with status 2 and preserved the clipboard.
- In the same staged session, both launcher checkbox states followed their selected behavior. Explicit `--output` saved directly on Enter. Explicit `--editor` opened the editor on Enter, and combining it with `--output` created the specified file only on Save. The single-action flows ignored Shift+Enter.
- `git diff --check` and the ClangFormat dry run for changed C++ files passed.
