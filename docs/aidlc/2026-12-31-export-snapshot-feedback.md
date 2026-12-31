# M20 — Export snapshot feedback

Status: Verified

## Inception

Copy and Save export the committed image at submission. Someone who keeps editing needs to know whether the PNG includes their latest changes. Use the existing desktop notification and history identity in the [capture design](../capture.md).

### Acceptance criteria

- [x] Each successful export sends one notification. A different committed state at completion produces the [M20](../roadmap.md#m20--export-snapshot-feedback) title and action-specific body, including on a new branch.
- [x] Matching states, including after undo, show the original success title and an empty body. Gestures, text drafts, pending crops and view changes alone retain that feedback.
- [x] Failures retain their titles and escaped details. Canceling Save sends nothing.
- [x] PNG pixels, profile, clean history state, pending close requests, automatic close preferences, modal behavior and direct capture feedback retain their existing behavior.

## Construction

- [x] Share the completion-time dirty state between feedback and automatic closing in [Workflow](../../apps/screenshot/workflow.cpp).
- [x] Check notification calls on the [private session bus](../../tests/CMakeLists.txt) alongside existing [export assertions](../../tests/session_test.cpp).
- [x] Update the [usage guide](../USAGE.md#export-and-close) and [capture design](../capture.md).
- [x] Record verification before completing M20.

## Verification and handoff

The sandbox blocked the private D-Bus socket. The focused run with local socket access passed the editor and PNG suites. The interactive Save failure case showed that Qt resolved the missing directory under the dialog's starting folder. The test now checks the escaped path returned by the dialog. Added a view-only Copy case to exercise navigation without a committed edit.

The focused session, editor and PNG suites passed in 49.80 seconds. The private notification service checked call counts, titles and bodies alongside the existing PNG, color profile, dirty-state and close assertions. The Save edit precedes queued completion.

`task test` passed all 12 suites in 79.15 seconds. `task format-check`, local Markdown links and anchors, and `git diff --check` passed. No M20 checks remain. M21 is next and M16 remains deferred.
