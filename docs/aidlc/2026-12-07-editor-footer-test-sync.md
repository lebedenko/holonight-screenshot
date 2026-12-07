# Stabilize the editor footer layout test

Status: Verified

## Inception

The pinned container acceptance run failed in `editorSavesOnlyOnRequest` while waiting for a frame swap after leaving crop mode with Escape. The test needs settled footer and viewport geometry, and the offscreen renderer can skip swapping an unchanged frame.

### Acceptance criteria

- The test checks the same footer and viewport heights before crop mode, during crop mode, and after both cancellation and application.
- Geometry checks use synchronous rendering on the offscreen platform.
- The focused test, full suite, and pinned acceptance check pass.

## Construction

- [x] Use synchronous window grabs for the existing layout assertions in [SessionTest](../../tests/session_test.cpp).

## Verification and handoff

- The original test reproduced the frame-swap timeout in the pinned container image, this time after applying the crop.
- The focused `editorSavesOnlyOnRequest` test passed with the offscreen software backend and local Wayland socket access.
- `git diff --check` and the clang-format dry run on `tests/session_test.cpp` passed.
- `task test` passed all 10 targets with local Wayland socket access.
- `task check` passed in the pinned container, including all 10 test targets, clang-tidy, and QML lint.
