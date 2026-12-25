# M3 — Annotation editor usability

Status: Verified

## Inception

Make Text and Annotation Box editing consistent, identify the target of inspector
changes and show activity during asynchronous exports. Preserve rendering,
preferences and export behavior. See the [capture design](../capture.md).

### Acceptance criteria

- [x] Both Select double-click and inspector Edit text open either text type
  with focus and the cursor at the end. Preserve gestures, keyboard conventions and
  geometry. Only changed drafts add an undo step.
- [x] The 264-pixel inspector distinguishes selected marks and defaults through
  drafts, shows a wrapping Select hint, and hides context during crop.
  Selected changes remain undoable and defaults persist across sessions.
- [x] Only the active export button shows progress with matching accessible
  text and stable geometry. Dialog cancellation, failure, snapshot isolation,
  editing, clean state and close behavior remain intact.
- [x] Verify the suite and live Wayland matrix at both sizes and zoom levels,
  including fractional scale, palette changes and standalone Qt.

## Construction

- [x] Extend [document hit testing](../../apps/screenshot/editor_document.cpp),
  [canvas editing](../../apps/screenshot/EditorCanvas.qml) and
  [inspector context](../../apps/screenshot/EditorProperties.qml).
- [x] Expose [export type](../../apps/screenshot/workflow.cpp) and reserve
  [toolbar space](../../apps/screenshot/Editor.qml).
- [x] Extend [document](../../tests/editor_test.cpp) and
  [session](../../tests/session_test.cpp) tests and update the
  [guide](../USAGE.md) and [design](../capture.md).

## Verification and handoff

- Built dev targets `editor-test` and `session-test`. Focused history, hit
  testing, editing, persistence and output lifecycle cases passed. The sandbox
  blocks local sockets, so session checks ran with socket access.
- The first toolbar comparison captured the old width before Qt delivered
  the resize. Waiting for the content item to resize fixed the test baseline.
- With local socket access, Qt Basic and Inter, `task test -- -R '^(editor|session)$'`
  passed both targets and `task test` passed all 11 targets.
- `task qml-lint`, `task format-check` and `git diff --check` passed.

### Test environment

The HoloNight style passed the focused cases. Two combined runs reached the
90-second session timeout before completion. Qt Basic with the system default
DejaVu Sans completed but wrapped the Annotation Box title onto two lines.
The existing single-line assertion also failed when linked against the original
QML resources from HEAD. The inspector header, test assertion and CTest timeout
remain unchanged. A temporary Fontconfig file selects Inter for standalone
tests without changing user or project settings.

### Live Wayland

Ran Qt Quick with Fusion and software rendering in isolated headless Sway at
125% scale. Used temporary preferences, a controlled capture source and test
clipboard helpers. The session tests drove the editor through Qt input events.

- Tested both entry points at Fit (1400 × 820) and 200% (760 × 520) with a
  nonzero crop origin. Checked focus, cancellation, undo and redo, movement,
  resize handles, sidebar toggling and keyboard access to Edit text.
- Switched light and dark application palettes live. Inspected rendered frames
  for the wrapping hint and selected context at both sizes.
- A temporary instrumented session test captured rendered Copying… and Saving…
  frames during 3840 × 2160 exports. Button positions stayed fixed. Edits and
  undo worked during export. Success and failure restored idle labels.
  The saved image matched the committed pixels. Cropped Annotation Box copy
  and save also matched each other and the committed document.

No pending M3 checks. The environment differences above remain reproducible limitations.
