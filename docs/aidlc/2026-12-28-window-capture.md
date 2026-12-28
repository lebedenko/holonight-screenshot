# Window capture and cursor policy

Status: Implemented

## Inception

Follow the [capture design](../capture.md). Desktop needs delayed focus lookup,
optional compositor frames and correct pointer policy without changing portal consent.

### Acceptance criteria

- [x] Window and Active Window capture the live identified target in isolation.
- [x] Decoration selection defaults off, persists independently and fails clearly when unavailable.
- [x] Desktop snapshots show one requested pointer and none on exclusion in isolated tests.
- [ ] Native hardware and software cursor qualification, including physical mixed DPI.

## Construction

- [x] Bind capture and focus protocols in [CaptureSession](../../src/capture/capture_session.cpp).
- [x] Connect CLI and [launcher policy](../../apps/screenshot/workflow.cpp) to native acquisition.
- [x] Exercise [protocol fixtures](../../tests/session_test.cpp), installed consumer and isolated sessions.

The baseline showed an output retaining a painted pointer after direct grim
inclusion. Desktop supplies a separate pre-cursor snapshot source. Its
[provider](../../src/capture/grim_acquisition.cpp) retains both layout checks
and passes owned pixels through without encoding a temporary PNG.

## Verification and handoff

On 2026-12-28, task test passed all 12 groups, including focus at expiry,
duplicate titles, ambiguous and stale IDs, interruption, launcher preferences,
CLI rejection, frozen selection, editor, clipboard and color picker. REUSE
lint passed. The portal linked against the CMake install in a disposable
prefix. Its private-bus Screenshot tests passed. A real authorized v3 Desktop
request exported the same pixels as the excluded Screen reference.

Desktop Pixman and GLES2 passed GTK pixel comparisons at 100–200% in
25-point steps, including an obscured target, CSD, concurrent captures,
a rotated mixed-scale layout and a delayed moving pointer. See the
[user guide](../USAGE.md) for third-party limitations. Native portal
interaction and hardware-dependent acceptance remain open.
