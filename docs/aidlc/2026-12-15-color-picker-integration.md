# Exercise Color Picker through its executable

Status: Verified

## Inception

Run the Color Picker against a private fake portal and clipboard helper so
CTest can verify the command without a Wayland compositor or a real clipboard.

### Acceptance criteria

- Normal and early responses copy uppercase RGB exactly once as plain text.
- Cancellation exits with status 2 and leaves the seeded clipboard intact.
- Malformed and out-of-range RGB, portal disappearance, and clipboard helper
  failure reach the expected error diagnostic and preserve the clipboard.
- The suite runs in native and installed-consumer builds.

## Construction

- Registered the [Qt Test suite](../../tests/color_picker_test.cpp) in both builds.
  The private D-Bus has no service directories, and a temporary clipboard
  helper records arguments and stdin. Error tests wait for the diagnostic
  immediately preceding the modal dialog and then stop the child.

## Verification and handoff

- `ctest --preset dev -R '^color-picker$' -V` passed all seven scenarios.
  Success and early response each copied `#A6FF00` once as `text/plain`
  and exited 0. Cancellation exited 2. Cancellation and all four error
  scenarios preserved seeded clipboard data.
- `task test` passed 11/11. The installed-consumer integration passed 9/9,
  including the same Color Picker suite.
- Tests used the host execution environment after the sandbox denied the
  private D-Bus socket bind.
- `git diff --check` and the C++ formatting check passed.
