# Keep the editor responsive during PNG export

Status: Verified

## Inception

The [Wayland performance profile](2026-12-14-wayland-performance-profile.md)
measured multi-second Copy and Save handlers on large textured captures.
The user-space samples showed libpng and zlib work in the export handlers,
which block the editor event loop until the operation returns.

This implements the deferred editor work separately from the
[TSan investigation](2026-12-18-tsan-dependencies.md). Capture APIs, direct
region output, CLI output, configuration and packaging remain unchanged.

### Acceptance criteria

- [x] The editor continues submitting frames during large Copy and Save operations.
- [x] Both operations export the same committed edit and preserve pixel data,
  atomic file replacement, clipboard ownership after exit, and error reporting.
- [x] Confirm close and repeated shortcut behavior while an export is active.
- [x] Repeat the single-output and mixed-scale performance workload.
- [x] Document export and close behavior in the [user guide](../USAGE.md).
- [x] Remove disposable profiling outputs and inactive runtimes while preserving
  benchmark logs, scripts, instrumented sources and ordinary builds.

## Construction

- [x] Submit immutable snapshots to one joined editor worker.
- [x] Track clean history IDs, guard exports and defer close across dialogs.
- [x] Exercise lifecycle, ordinary tests, instrumented dependencies and both Sway layouts.

## Verification and handoff

[Workflow](../../apps/screenshot/workflow.cpp) owns the single-use QThread.
[EditorDocument](../../apps/screenshot/editor_document.h) exposes committed
state IDs independently of UI revisions. [Editor.qml](../../apps/screenshot/Editor.qml)
gates both actions and reports modal dialogs. See the [capture design](../capture.md)
for completion, clean history and close behavior.

### Ordinary checks

- Focused editor and PNG CTest targets passed. [Editor tests](../../tests/editor_test.cpp)
  cover clean history across branches. [PNG tests](../../tests/png_output_test.cpp)
  retain the original file handle across replacement and check encoding errors,
  cancellation, helper failures, decoded pixels and color profiles.
- The [session tests](../../tests/session_test.cpp) passed all 21 focused rows
  including setup and teardown. The helper records readiness after reading the PNG
  and waits for a release file. Tests exercise duplicate input, undo, redo,
  branching, close, active gestures, text, crop, modal help, errors and teardown.
  Existing redaction and clipboard comparisons now wait for worker completion.
- `task test` passed 11/11 in 64.42 s with unchanged timeouts. Socket-based
  tests ran outside the sandbox after it blocked the Wayland test registry.
  `clang-format --dry-run --Werror` on changed C++ files and `git diff --check` passed.

### ThreadSanitizer

Rebuilt `build/tsan-deps/app` with its existing instrumented Qt and isolated
compiler runtime. Ran its offscreen `tests/session-test editorExportInFlight
editorOutputLifecycle` three times with hover enabled and `TSAN_OPTIONS=halt_on_error=0`.
All three returned zero with 19 passes each in 46.36, 47.59 and 47.50 seconds.
No reports involved worker publication, shared image storage, queued result
handling or teardown.

`python3 scripts/run-tsan.py --test-dir build/tsan-deps/app -V` with
`-R '^(editor|png-output|session)$'` and then without the filter returned 8
both times. Compared `build/export/{group,suite}.log` with
`build/tsan-deps/final-app-suite1.log`. The full run matched its report
families and counts. Both runs passed editor and all seven PNG assertions,
then PNG failed with the Qt connection vector race and use-after-free
involving maybeSignalConnected. The CLI clipboard child exited 66 with the
libdbus lock inversion. The full run added four libdbus inversions in the
color picker group. Both session runs passed all ten in-flight rows and
reached the Copy failure row before the unchanged 90 s timeout. Later session
coverage remains incomplete under TSan. No suppressions or timeout changes.

### Wayland comparison

Local probes and logs are in ignored `build/export/`. RelWithDebInfo copies
of e6b62cc and the implementation used private pixman Sway sessions, Qt Quick
software rendering, fresh state per process, a seeded Qt texture window per
output and the previous single and mixed geometries. The harness used full
desktop editor captures, Ctrl+Minus, five paced rectangle steps, then Ctrl+C or
Ctrl+S with a fixed Save path. A second drag was scheduled 50 ms after shortcut
dispatch. QtTest injected input directly into the editor window. The private
test bus had no notification service. The comparison focused on editor export,
excluding the separate region-selection startup measurement.

Two warmups preceded ten measured processes per operation, version and layout.
Times are medians in ms. Return measures the shortcut dispatch through return,
including QtTest overhead. Input measures second press to next frameSwapped.
Frames count submissions after that press and before completion. Total ends
when synchronous output returns or the queued completion starts. RSS is the
process high-water mark in MiB at completion.

| Raster | Action | Version | Return | Input | Frames | Total | RSS |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 3840 × 2160 | Copy | before | 1564.5 | — | 0 | 1540 | 347.6 |
| 3840 × 2160 | Copy | after | 6 | 17 | 7 | 1526 | 379.6 |
| 3840 × 2160 | Save | before | 1578.5 | — | 0 | 1554.5 | 301.9 |
| 3840 × 2160 | Save | after | 6 | 17 | 7 | 1550 | 334.1 |
| 7680 × 2160 | Copy | before | 3131.5 | — | 0 | 3130 | 417.5 |
| 7680 × 2160 | Copy | after | 16.5 | 20 | 7 | 3190.5 | 433.3 |
| 7680 × 2160 | Save | before | 3158 | — | 0 | 3158 | 363.6 |
| 7680 × 2160 | Save | after | 15 | 20 | 7 | 3245 | 427.5 |

Synchronous output delayed the second press until completion. Every measured
asynchronous run submitted seven frames after the press and committed state 3
before completion of state 2. The initial mixed-scale second press missed the
zoomed canvas. We repeated the asynchronous mixed series with the second
press 18 × 12 logical pixels above and left of center. Use mixedafter2.log
for that series. Each pair decoded identically with Pillow and wl-paste
retrieved the PNG after process exit. Final before/after images also matched
on both layouts.

Total medians changed by less than 3% with concurrent drawing. Some runs
overlapped test execution, so small timing differences are inconclusive.
Median peak RSS rose 16–64 MiB. The image provider renders an updated canvas
while the snapshot is live, allowing an extra 31.6 or 63.3 MiB 32-bit raster.
Copy also buffers compressed output, so its peak can occur later. The
mixed run without a second edit stayed within 1 MiB of the baseline median
for both operations. Retain synchronous snapshot rendering for now.

### Documentation and profiling cleanup

Checked the guide against Workflow, Editor.qml, EditorDocument and the
configuration defaults. Both close preferences still default to `true`.
All local Markdown links and anchors in the two changed files resolved,
and `git diff --check` passed. The earlier 11/11 ordinary test result applies
because this follow-up changed only documentation and local profiling artifacts.

Removed 14 benchmark PNGs, six executables, both profiling `out/` trees,
`build/export/runtime.SHQ7IA` and ten private `/tmp/hn-runtime.*` directories.
Checked ownership, contents, symlinks, host processes and sockets before
removal. All three leftover sockets refused connections. No targets were
skipped. The removed entries accounted for 729.4 MiB of allocated space.
Checksums matched before and after cleanup for the benchmark logs, harness
scripts, fixture source and both instrumented workflow copies.
