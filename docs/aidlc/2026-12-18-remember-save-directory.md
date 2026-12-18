# Remember the last screenshot save directory

Status: Verified

## Inception

The editor currently opens Save at the configured default every time. Remember the last successful interactive destination across captures, restarts and reboots using existing [editor state](../capture.md).

### Acceptance criteria

- [x] Save starts in the last successful interactive save folder, then falls back to the configured directory, Pictures and home. Ignore relative or unavailable state without clearing it.
- [x] Cancellation, failed saves, copies and explicit output leave the preference unchanged.
- [x] A state write failure warns and preserves export success and normal close behavior.

## Construction

- [x] [Resolve the directory](../../apps/screenshot/config.cpp) on each Save and [persist it](../../apps/screenshot/workflow.cpp) before automatic exit.
- [x] Cover fallback and export behavior with isolated [session tests](../../tests/session_test.cpp).
- [x] Update [usage](../USAGE.md) and [capture](../capture.md) documentation.

## Verification and handoff

- `task test -- -R '^(session|png-output)$'` passed both tests with local sockets enabled. The sandbox blocked the session fixtures on the initial run.
- `task test` passed all 11 suites. Clang-format checks on the changed C++ files and `git diff --check` passed.
- In isolated headless Sway, visually confirmed the native GTK dialog opened in Pictures with fresh state. GTK did not submit the simulated save, so the first successful save used the Qt dialog. Verified that Chosen/result.png existed, the editor exited successfully and editor.ini contained the absolute Chosen path. After relaunch, the native GTK dialog opened in Chosen and listed result.png.
- No machine reboot was performed. Persistence across restarts was verified using on-disk XDG state.
