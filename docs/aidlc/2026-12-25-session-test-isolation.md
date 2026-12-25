# Isolate session configuration tests from remembered save directories

Status: Verified

## Inception

[Roadmap M1](../roadmap.md) addresses a failure in `configPathsAndValidation`.
The reported baseline failed with existing preferences and passed with an isolated
home. After checking invalid XDG paths, the test restored only the configuration
root. A valid remembered directory in the user's fallback editor state could then
override the configured test directory. Keep production behavior unchanged.

### Acceptance criteria

- [x] Unset, empty and relative XDG paths resolve under a temporary home.
- [x] Both fixture paths are restored before loading configuration. A conflicting
      home preference cannot override the configured test directory.
- [x] Valid fixture state still takes precedence and all 11 targets pass.
- [x] Formatting and whitespace checks pass.

## Construction

- [x] Record the [roadmap](../roadmap.md) and baseline.
- [x] Seed a temporary home and guard environment changes in
      [SessionTest](../../tests/session_test.cpp).
- [x] Check restored paths and reuse save-directory lifecycle coverage.

## Verification and handoff

- `cmake --build --preset dev --target session-test` passed.
- Offscreen `configPathsAndValidation` passed with the existing home and
  again with a fresh temporary `HOME`.
- `saveDirectoryFallback` passed in the sandbox. The sandbox blocked the local
  socket at `registry.connectInProcess()` in `editorOutputLifecycle`. With socket
  access, both tests passed, including all ten lifecycle rows. The successful
  dialog save checks that remembered fixture state overrides a different
  configured directory.
- `task test -- -R '^session$'` passed with socket access (81 passed, none skipped).
- `task test` passed all 11 targets with socket access.
- `task format-check` and `git diff --check` passed.

No pending checks or blockers.
