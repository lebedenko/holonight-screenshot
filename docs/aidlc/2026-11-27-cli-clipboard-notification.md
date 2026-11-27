# CLI clipboard notification

Status: Implemented

## Inception

Direct CLI captures can copy an image successfully without posting the desktop notification used by the launcher. Send the same confirmation for direct CLI clipboard captures, including `--region`.

### Acceptance criteria

- [ ] A successful CLI region capture copies the PNG and sends “Copied to clipboard.” to the desktop notification service.
- [ ] A notification service failure preserves the successful CLI clipboard exit status.

## Construction

- [x] Reuse the [existing notification sender](../../apps/screenshot/workflow.cpp) and keep the CLI alive until the notification call finishes or the one-second timeout expires.

## Verification and handoff

- `task test` passed all 9 suites outside the sandbox. The initial sandboxed session run could not bind local Wayland sockets.
- A private D-Bus session with a mock notification service received exactly one “Copied to clipboard.” notification from the successful CLI screen capture in `SessionTest::cliClipboard`. The failed clipboard helper case sent none.
- Pending compositor verification for an interactive `--region` capture. Region and screen captures share the clipboard completion path.
- An explicit D-Bus timeout or rejection was not exercised by the mock service.
