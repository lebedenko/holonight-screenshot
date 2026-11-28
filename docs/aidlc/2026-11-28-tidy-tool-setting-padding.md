# Tool setting padding diagnostic

Status: Verified

## Inception

Clang's padding analyzer flags the editor's internal `ToolSetting` struct. Reorder its fields and update the settings table while preserving every tool, key, type, and validation bound.

### Acceptance criteria

- [x] Clang-tidy accepts the screenshot workflow.
- [x] The development test suite passes.

## Construction

- [x] Reorder the fields and corresponding aggregate initializers in [workflow.cpp](../../apps/screenshot/workflow.cpp).

## Verification and handoff

- Focused clang-tidy passed for both compile commands for `workflow.cpp`, using the same compiler-flag translation as the repository's quality script.
- `task check` passed formatting, licensing, build, clang-tidy across 21 translation units, and QML lint. Eight of nine test targets passed in the sandbox. The session target could not connect to the mock Wayland server.
- `ctest --preset dev -R '^session$' --output-on-failure` passed outside the sandbox.
- `git diff --check` passed.
