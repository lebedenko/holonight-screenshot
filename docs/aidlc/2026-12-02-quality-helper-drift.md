# Restore the shared quality helpers

Status: Verified

## Inception

The umbrella drift check requires identical standalone helpers in every declared
submodule. Screenshot uses the shared filename for its custom task runner and
is missing the shared regression script.

### Acceptance criteria

- [x] Both shared helpers match the umbrella byte for byte and their regressions pass.
- [x] Existing Screenshot tasks retain their formatting scope, analyzer options,
  `TIDY_JOBS` support, and failure behavior.

## Construction

- [x] Move the [custom runner](../../scripts/screenshot_quality.py) and update
  its [Taskfile callers](../../Taskfile.yml).
- [x] Copy the [shared helper](../../scripts/quality.py) and its
  [regressions](../../scripts/test-quality.py) from the umbrella.

## Verification and handoff

- Byte comparisons confirmed both shared copies and the unchanged custom runner.
- `python3 scripts/test-quality.py` passed both shared regressions.
- `task format-check` and `task license-check` passed.
- `task test` built against installed host dependencies and passed eight CTest
  entries. The session test could not bind a Unix socket in the sandbox.
  `ctest --preset dev --rerun-failed` passed that entry with socket access,
  covering all nine entries across the two invocations.
- Clang-tidy, Clazy, and Cppcheck passed through the commands used by the
  internal analysis tasks and reused the dev build. Clang-tidy used `TIDY_JOBS=4`.
- `git diff --cached --check` passed.
