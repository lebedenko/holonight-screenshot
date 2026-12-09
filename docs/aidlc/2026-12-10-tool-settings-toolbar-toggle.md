# Tool settings toggle after Save

Status: Verified

## Inception

Move the editor’s tool settings toggle between Save and Close. Use a bundled right-sidebar icon and the existing workflow visibility setting. See the [capture design](../capture.md).

### Acceptance criteria

- [x] The icon-only toggle appears immediately after Save and before Close. It appears checked while the sidebar is visible and uses the corresponding Show or Hide tool settings label for its tooltip and accessible name.
- [x] Tab moves from Save to the toggle, Space toggles checked state and sidebar visibility, and a fresh editor restores the saved state.
- [x] The existing canvas layout and tool property checks still pass.

## Construction

- [x] Update the [editor toolbar](../../apps/screenshot/Editor.qml) and [bundle](../../apps/screenshot/launcher.qrc) the [right-sidebar icon](../../apps/screenshot/icons/sidebar-right.svg).
- [x] Update the [README](../../README.md) and extend the sidebar and icon checks in the [session tests](../../tests/session_test.cpp).

## Verification and handoff

- The focused `session-test editorSidebarToggle` passed on Qt 6.12.1 with the offscreen platform and mock Wayland server. The sandboxed attempt stopped during mock Wayland setup, so the passing run used approved execution outside the sandbox.
- `task qml-lint` passed with zero warnings.
- `task test` passed all 10 suites outside the sandbox. The first run identified the expected icon list in `editorSavesOnlyOnRequest`. The focused rerun passed both editor cases after adding the new icon to that list.
