# Keep the editor responsive during PNG export

Status: Draft

## Inception

The [Wayland performance profile](2026-12-14-wayland-performance-profile.md)
measured multi-second Copy and Save handlers on large textured captures.
The user-space samples showed libpng and zlib work in the export handlers,
which block the editor event loop until the operation returns.

Release disposition for 0.1.0: defer the export architecture change.
The local profile verified decoded output and clipboard ownership after exit.
Include responsiveness as a separate change with its own acceptance.

### Acceptance criteria

- [ ] The editor continues submitting frames during large Copy and Save operations.
- [ ] Both operations export the same committed edit and preserve pixel data,
  atomic file replacement, clipboard ownership after exit, and error reporting.
- [ ] Confirm close and repeated shortcut behavior while an export is active.
- [ ] Repeat the single-output and mixed-scale performance workload.

## Construction

Pending design and implementation.

## Verification and handoff

Pending implementation.
