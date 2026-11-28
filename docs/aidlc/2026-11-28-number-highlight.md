# Number tool drag-to-highlight

Status: Verified

## Inception

Extend the Number tool so a drag can frame screenshot content with a numbered highlight, following the [showcase mockup](../mockups/showcase.png). Keep the existing Number controls and document API.

### Acceptance criteria

- A click, a release within six canvas pixels, or a purely vertical drag places a badge at the press point.
- A leftward or rightward drag previews a transparent rounded outline in the badge color, two source pixels wide. The badge sits at the midpoint of the starting edge, with symmetric height based on the larger of the badge radius and vertical drag distance. The drag endpoint is clamped to the visible image.
- Both parts select, move, and delete together. Release commits one number and one undo step. Cancel leaves numbering and history untouched.

## Construction

- [x] Store the optional endpoint as the second point of the existing Number mark so movement and history carry both points together. Share the rounded outline between rendering and selection. [Editor document](../../apps/screenshot/editor_document.cpp)
- [x] Cover clicks, jitter, drag direction and height, preview isolation, selection, movement, cancellation, and history. Exercise the QML mouse path at 200% zoom with a nonzero crop origin. [Editor tests](../../tests/editor_test.cpp) and [session tests](../../tests/session_test.cpp)

## Verification and handoff

- `task test -- -R '^editor$'` passed.
- Compared a rendered leftward highlight with the showcase mockup. The badge overlapped the midpoint of the starting edge, and the rounded outline left the content visible.
- The sandboxed `task test` run passed eight suites. The session suite could not bind its local Wayland socket. All nine suites passed outside the sandbox, including the QML gesture check with the test Wayland server.
- `git diff --check` and the clang-format check on the four edited C++ files passed.
