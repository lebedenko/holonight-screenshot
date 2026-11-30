# Round the annotation color picker

Status: Verified

## Inception

Match the editor zoom controls' 8 px corner radius and use a transparent, semibold title aligned with the dialog body. The scope is the annotation color dialog.

### Acceptance criteria

- [x] The dialog uses an antialiased, rounded window surface with a 1 px mid-palette border. The title uses the window text color and inherits the theme size.
- [x] Stroke and fill open the dialog with four visible corners, an aligned title, and fully visible footer buttons during body scrolling at 760 × 520 and a larger size. Verify contrast in both light and dark palettes on Hyprland.
- [x] The focused color editing and focus restoration test, QML lint, and full test suite pass.
- [x] The existing quality gate accepts the annotation color picker's D-Bus code and session test.

## Construction

- [x] Give [EditorColorDialog.qml](../../apps/screenshot/EditorColorDialog.qml) a rounded background and a transparent title label outside the existing scrollable body. Keep the separate footer.
- [x] Use compile-time string views and a shared, normalized slot signature in the picker's [D-Bus request code](../../apps/screenshot/workflow.cpp). Use the equivalent RGBA components in the [session test](../../tests/session_test.cpp).

## Verification and handoff

- The focused `editorColorDialogEditsSelectionAndRestoresFocus` test passed.
- `task qml-lint` and `git diff --check` passed. `task test` passed all nine CTest entries with the local socket access required by the session tests.
- On Hyprland, a temporary Qt Test window loaded the production sidebar and dialog with a fixture document. Clicking each swatch passed layout checks in light and dark palettes at 760 × 520 and 1080 × 720. The title lined up with the body, and the title and both buttons stayed in place and fully visible while the body scrolled. The harness increased body spacing where needed to exercise overflow.
- Rendered item captures confirmed four transparent corner pixels and a transparent title background in all eight cases. The measured title-to-surface contrast was 17.62:1 in the light fixture palette and 13.44:1 in the dark fixture palette.
- The standalone Clazy run reproduced findings for global `QString` objects, the D-Bus slot signature, and a test color literal. After the fixes, `task check` exited successfully, including Clazy, Cppcheck, Valgrind, and all nine CTest entries in both the development and ASan/UBSan builds.
