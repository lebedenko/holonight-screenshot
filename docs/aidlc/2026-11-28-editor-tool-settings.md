# Remember annotation tool settings

Status: Verified

## Inception

Remember each annotation tool's sidebar defaults across captures and launches in the existing editor state file. See the [capture design](../capture.md) and [configuration documentation](../../README.md).

### Acceptance criteria

- [x] Opening a capture through the launcher or `--editor` restores valid per-tool settings over TOML and built-in defaults. Missing or invalid entries fall back individually.
- [x] Sidebar changes with no selection write only the changed setting, preserving geometry and unrelated defaults. Write failures log a warning and leave the current edit active.
- [x] Selected-annotation edits are undoable and leave saved defaults intact. Each capture opens at Fit with Select active.

## Construction

- [x] Signal default changes from [EditorDocument](../../apps/screenshot/editor_document.cpp). Keep the persisted keys, validation, and I/O in [Workflow](../../apps/screenshot/workflow.cpp).
- [x] Update the [session regression](../../tests/session_test.cpp) and [configuration documentation](../../README.md).

## Verification and handoff

- `ctest --preset dev -R '^(editor|session)$'` passed both suites with local socket access for the fake Wayland server. The regression covers a Qt Quick sidebar edit, per-tool values, transparent fill, invalid-entry fallback, geometry preservation, reopening from the launcher, and a fresh workflow configured for `--editor`. It also checks Fit, Select, and undo after editing a selected mark.
- `task test` passed all 9 suites with local socket access.
- `git diff --check` and `clang-format --dry-run --Werror` on the changed C++ files passed.
- Code review confirmed the document applies the value before emitting the save signal, and Workflow warns on a QSettings sync error. No disk-write fault or live compositor check was exercised.
