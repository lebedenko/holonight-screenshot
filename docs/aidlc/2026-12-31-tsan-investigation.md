# M22 ThreadSanitizer investigation

Status: Verified

## Inception

Recheck the current editor, capture and picker against the
[previous investigation](2026-12-18-tsan-dependencies.md). The open
questions are whether painter workers write overlapping bytes in one
job, which objects own the D-Bus message, string, byte array and
QVariant storage, and which condition is destroyed during wakeup.
Recheck the Qt signal vector, private bus lock cycle, join controls
and startup and teardown timing. Keep experimental changes and logs
in ignored build/m22. Preserve the standard gate and its 90-second
session limit, assertions and child checks.

### Acceptance criteria

- [x] Verify the runtime, debug identity and loaded libraries for three
      builds with matching GLib. Account for every expected session row,
      including interrupted runs and separate retries.
- [x] Compare painter ranges, completion and pixels with serial rendering.
      Identify owners and ordering at report time or document specific
      blockers and reproducible follow-up steps for each family.
- [x] Verify a private QtGui build in process maps. Trace three isolated
      attempts per dispatch mode with the 120-second function limit.
      Check every cross-segment intersection and match same-process
      reports by worker and address. Compare active pixel bytes for
      identical inputs and count unmatched jobs. If isolation misses
      the worker pair or its path, replay session once with the original
      90-second limit. Preserve partial evidence and record any gaps.
- [x] Trace system Qt on three private offscreen buses per row for
      clipboard copy and picker success, early response, missing
      notification service, rejection, timeout and cancel. Preserve
      QtTest waits, assertions, child checks and 90/45-second limits.
      Record all 21 outcomes, exits, reports, timeouts and trace gaps.
- [x] Verify executable, Qt Core, Qt D-Bus and libdbus identities and
      debug files offline. Follow PickColor and Notify through reply,
      watcher, response and teardown. Compare condition allocation,
      broadcast and destruction, mutex release and reference drops.
      Track message copies, argument lists, QVariant and string and
      byte-array storage. Match both accesses by PID, thread, range
      and lifetime with report stacks. Separate lock cycles. Compare
      saved notification and cancel reports. Retry once per affected
      row for an optimized-out owner and document unresolved evidence.
- [x] Repeat standalone probes and overlay five times, affected cases
      three times per configuration and the full boundary suite twice.
      Record the separate standard gate and ordinary checks.

## Construction

- [x] Finish the boundary investigation with a replacement full suite,
      verified runner controls, separate outcomes for the 37 missing
      rows and three direct PNG runs compared with the model probe.
- [x] Check the saved builds with the validated Clang runtime and
      GLib 2.90.3. Ninja found no stale targets in any build.
- [x] Add a separate diagnostic runner and verify failure handling.
- [x] Compare system and instrumented Qt with the boundary runs. Check
      five overlays and three groups each, recover every missing session
      function against the 98 saved rows and compare stacks by process.
- [x] Trace the private QtGui painter, compare six isolated runs and
      inspect the single timed-out session replay.
- [x] Check the cancel pilot and refine the private probes for QString
      allocation, final field release and condition deallocation.
- [x] Correct QtTest failure parsing and check the timeout logs against
      the discovered rows. Preserve the original results.
- [x] Collect private GDB traces under build/m22/dbus and check
      report ownership, ordering, evidence links and whitespace.
- [x] Collect traces and classify findings. Use a separate record and
      regression test for any confirmed application defect.

## Verification and handoff

### Boundary suite results

The [matrix log](../../build/m22/matrix.log) records exit code 8 for
each completed suite. Its last entry is `boundary full2 start`.
The [second full-suite log](../../build/m22/boundary-full2/log) ends
during `grim`, with two passes recorded and no suite exit code.
The recheck found no active runner. Preserve this interrupted attempt
and run the replacement in `build/m22/boundary-replacement`.

| CTest | [Full 1](../../build/m22/boundary-full1/log) | [Group 1](../../build/m22/boundary-group1/log) | [Group 2](../../build/m22/boundary-group2/log) | [Group 3](../../build/m22/boundary-group3/log) | Full 2 at review |
|---|---|---|---|---|---|
| capture, cli | Passed | Outside selection | Outside selection | Outside selection | Passed |
| grim | Passed | Outside selection | Outside selection | Outside selection | No final result |
| region, launcher, region-preview | Passed | Passed | Passed | Passed | No result |
| png-output | Passed | Passed | Failed | Failed | No result |
| countdown, editor, region-overlay | Passed | Outside selection | Outside selection | Outside selection | No result |
| session | Timeout, 90.01 s | Timeout, 90.02 s | Timeout, 90.01 s | Timeout, 90.01 s | No result |
| color-picker | Failed | Failed | Failed | Failed | No result |
| **Passed** | **10/12** | **4/6** | **3/6** | **3/6** | **2 recorded** |
| **Matrix exit code** | **8** | **8** | **8** | **8** | **Interrupted** |

All five additional standalone `region-overlay` runs passed with
matrix exit code 0 each.

The first replacement attempt ran inside the sandbox.
[CTest](../../build/m22/boundary-replacement/log) exited 8 with eight
passes. `capture`, `cli`, `grim`, `region`, `launcher`, `editor`,
`region-preview` and `region-overlay` passed. `countdown` failed
at `wl_client_create` and the sandbox denied the private D-Bus
socket for `session` and `color-picker`. The [maps](../../build/m22/boundary-replacement/maps)
were empty. `png-output` failed despite 11 passes with a
[race and heap-use-after-free](../../build/m22/boundary-replacement/report.108).
The [exit log](../../build/m22/replacement.log) and all attempt files
remain separate from the repeat with socket and process access.

The [replacement suite](../../build/m22/boundary-full2-repeat/log)
used `matrix.run("boundary", "full2-repeat")` from
`build/m22/matrix.py` with the original CTest preset and environment.
The [matrix exit log](../../build/m22/full2-repeat.log) records CTest
exit 8 after 135.21 seconds. Ten of twelve tests passed.

| CTest | Outcome | Seconds |
|---|---|---:|
| capture | Passed | 0.03 |
| cli | Passed | 1.03 |
| grim | Passed | 20.37 |
| region | Passed | 0.08 |
| png-output | Passed | 5.20 |
| countdown | Passed | 1.60 |
| session | Timeout | 90.01 |
| launcher | Passed | 8.14 |
| editor | Passed | 0.25 |
| region-preview | Passed | 1.26 |
| region-overlay | Passed | 4.97 |
| color-picker | Failed | 2.25 |

The [process maps](../../build/m22/boundary-full2-repeat/maps)
identify all eight `report.<pid>` files in the same directory.
Each contains one lock-order inversion. The screenshot CLI was
PID 236284, the color-picker test was 237255 and its six picker
children were 237259, 237266, 237274, 237286, 237293 and 237783.
All six picker cases again failed on exit 66. PNG had 11 passes
and no sanitizer report.

QtTest reported 11 passes and zero failures for `png-output` in all
four completed runs. CTest reported failures in groups 2 and 3.
The direct runs and stack comparison below support a sanitizer exit
as the explanation.

Each completed run had six `color-picker` failures. The picker exited
66 in each case. The expected exit code was 0 for `success`,
`early-response`, `no-notification-service`, `notification-rejected`
and `notification-timeout`, and 2 for `cancel`.

### Session coverage

I compared the `7:`-prefixed results in each completed CTest log with
the [saved QtTest data tags](../../build/m22/clean/datatags). This
excluded the repeated output in the failure summary. All four runs
reported the same first 61 rows in inventory order. Each run accounted
for **98 rows** with **60 passed, 1 failed and 37 without a recorded
outcome**. Separately, `initTestCase()` passed and `cleanupTestCase()`
had no recorded outcome.

In every run, `cliClipboard(copy)` failed because the CLI exited 66
instead of 0. `cliClipboard(helper failure)` passed. The last recorded
pass was `editorExportInFlight(view)`. The logs leave the active row
at timeout unknown.

The replacement reported the first 59 rows in inventory order,
with 58 passes, the same `cliClipboard(copy)` failure and 39 rows
without outcomes. The last pass was `editorSaveDuringEdit()`.
Setup passed and cleanup was absent. The two earlier
`editorExportInFlight` passes remain in the original four logs.

The original 37 rows without outcomes were

- The nine remaining `editorExportInFlight` cases from `undo` through
  `destroy`.
- `saveDirectoryFallback`.
- All ten `editorOutputLifecycle` cases.
- The final 17 rows from `ctrlUpdatesShapePreviewAndMouseReleaseChoosesGeometry`
  through `screenOutput`.

The [recovery log](../../build/m22/recovery.log) uses the 17 distinct
functions in the last 37 inventory rows, in order. From the component
root, reproduce with a new output directory using

```sh
export LD_LIBRARY_PATH="$PWD/build/tsan-deps/qt/lib"
export QT_PLUGIN_PATH="$PWD/build/tsan-deps/qt/plugins"
export QML_IMPORT_PATH="$PWD/build/tsan-deps/qt/qml"
export SESSION_DEBUG_DIR="$PWD/build/m22/debug"
python3 tests/tsan/session_matrix.py build/m22/boundary build/m22/recovery-next \
  --function-timeout 120 \
  $(awk 'NR > 61 && !seen[$2]++ {print "--function", $2}' build/m22/clean/datatags)
```

Each function has its own `qt.log`, `maps`, `debugger.log`,
`status.json`, `result.json` and any `report.<pid>` under
`build/m22/recovery`. The runner retries each missing tag in a
separate directory. The maps show Qt 6.12.1, the matching offscreen
plugin and Qt Quick modules, the boundary D-Bus library and GLib
2.90.3.

The [recovery matrix](../../build/m22/recovery/matrix.json) records
all 17 attempts. The runner exited 1. All 39 selected rows passed,
including the two repeats `editorExportInFlight(unchanged)` and
`editorExportInFlight(view)`. All 17 setup and cleanup pairs passed.
No tags were missing, so no retries ran. The 12 functions outside
the table exited 0 with no reports. These five exited 66 in both
the test and wrapper.

| Function | Passed rows | TSan report |
|---|---:|---|
| editorOutputLifecycle | 10 | [Three data races](../../build/m22/recovery/editorOutputLifecycle/report.235980) |
| numberHighlightOnZoomedCroppedCanvas | 1 | [Lock-order inversion](../../build/m22/recovery/numberHighlightOnZoomedCroppedCanvas/report.236513) |
| editorKeyboardHelp | 1 | [Lock-order inversion](../../build/m22/recovery/editorKeyboardHelp/report.237193) |
| editorSavesOnlyOnRequest | 1 | [Lock-order inversion](../../build/m22/recovery/editorSavesOnlyOnRequest/report.237534) |
| annotationBoxAtTwoHundredPercent | 1 | [Lock-order inversion](../../build/m22/recovery/annotationBoxAtTwoHundredPercent/report.237934) |

The recovery inventory matched the saved data tags byte for byte.
Comparing function and tag in order, the original 61 rows and the
37 newly observed rows cover **98 distinct rows**. Across those
attempts there were **97 QtTest passes, one failure and zero missing
rows**. The separate process failures above remain open.

### Diagnostic runner controls

The saved [clean control](../../build/m22/clean/matrix.json) for
`shutdownDuringProbe` passed all three checks including setup and
cleanup. The test and wrapper exited 0 with no issues or reports.
The [forced timeout](../../build/m22/timeout/matrix.json) passed four
of five `windowCaptureInterrupted` tags. Both the function and its
separate retry retained the missing `timeout` tag and cleanup, child
exit −9, wrapper exit 137 and successful stack captures in the
[initial](../../build/m22/timeout/windowCaptureInterrupted/debugger.log)
and [retry](../../build/m22/timeout/windowCaptureInterrupted-retry-4/debugger.log)
debugger logs.

The first [unknown selection](../../build/m22/unknown/functions.stderr)
stopped at discovery because the sandbox blocked the private D-Bus
socket. With socket access, `--function unknownSelection` returned 2
after discovery and [rejected the selection](../../build/m22/unknown-check.log).
The [clipboard control](../../build/m22/clipboard/matrix.json) returned
1. The [QtTest log](../../build/m22/clipboard/cliClipboard/qt.log)
records CLI exit 66 instead of 0 for `copy` and a pass for
`helper failure`. The [CLI report](../../build/m22/clipboard/cliClipboard/report.169080)
records a lock-order inversion. The session test and wrapper exited 1
and the runner flagged the QtTest failure, sanitizer report and
nonzero exit. The recovery run also exercised a sanitizer exit with
all QtTest checks passing. No runner correction was needed.

### PNG process exits

Ran `build/m22/boundary/tests/png-output-test` three times from the
boundary tests directory with the matrix Qt paths, offscreen platform,
empty platform theme and `halt_on_error=0`. Each attempt used its own
`build/m22/png-direct/<attempt>/report` prefix and retained `qt.log`
and the process status.

| Attempt | PID | Exit | QtTest passed / failed | Reports |
|---|---:|---:|---:|---:|
| [1](../../build/m22/png-direct/1/status.json) | 232574 | 0 | 11 / 0 | 0 |
| [2](../../build/m22/png-direct/2/status.json) | 235764 | 0 | 11 / 0 | 0 |
| [3](../../build/m22/png-direct/3/status.json) | 235911 | 0 | 11 / 0 | 0 |

The [group 2 report](../../build/m22/boundary-group2/report.159838)
contains a data race and heap-use-after-free. [Group 3](../../build/m22/boundary-group3/report.160445)
contains a data race. Both show `QThread::started` reaching
`maybeSignalConnected` at `qobject.cpp:468` while the main thread
resizes the signal vector in `QFileSystemModelPrivate::init` via
`QFileDialogPrivate::createWidgets`. Group 2 also shows the read at
line 472 against `deleteOrphaned` during model destruction. The
[second model probe](../../build/m22/model2.report.158054) has both
read sites, the same resize and deletion paths, and matching model
initialization sites at lines 2158 and 2165.

All five [model probes](../../build/m22/probes.log) exited 66 with
reports. CTest checks the executable's exit after QtTest prints its
totals. The reports and probe exits support a TSan failure after
successful assertions. The saved CTest logs omit the numeric PNG
exits. None of the three direct attempts reproduced exit 66, so
the exact exit in groups 2 and 3 remains unconfirmed.

### Comparison builds

The three `ninja -C build/m22/<configuration> -n` checks reported
`no work to do`. The saved CMake configurations link TSan from
`build/runtime-check/resource`. Both the compiler and the runtime
build identify Clang 23.1.7. All 39 test and application executables
export `__tsan_init` and `___interceptor_pthread_clockjoin_np`.
The [wait probe](../../build/m22/probes.log) also records Qt binding
the join call to the executable. CTest sets 90 seconds for session
in each build.

The [identity check](../../build/m22/identity.log) lists ELF build
IDs and instrumentation. All six saved debug files matched the
corresponding system Qt Core, DBus, Gui, Test, GLib and libdbus
libraries by ELF ID and filename. The instrumented libraries carry
embedded debug information. The system Qt Quick, QML, Widgets,
Wayland and other modules marked `missing` lack matching debug
information in the saved directory. Some system stacks stop at the
first library frame. I used the matched files to resolve
[module offsets](../../build/m22/offsets.log) with LLVM symbolizer.

### Comparison runs

From the component root I ran `python3 build/m22/matrix.py system qt`
with a clean environment, the user runtime directory and Wayland
display, and access to private D-Bus sockets and process maps.
The [matrix log](../../build/m22/comparison.log) gives each CTest exit
and elapsed time. Each linked attempt directory holds `log`, `maps`
and any `report.<pid>` files. Report counts below count files.

| Overlay | System exit / seconds / reports | Qt exit / seconds / reports | Boundary exit / seconds / reports |
|---|---|---|---|
| 1 | [8 / 4.65 / 1](../../build/m22/system-overlay1/log) | [0 / 5.19 / 0](../../build/m22/qt-overlay1/log) | [0 / 5.24 / 0](../../build/m22/boundary-overlay1/log) |
| 2 | [8 / 4.70 / 1](../../build/m22/system-overlay2/log) | [0 / 5.48 / 0](../../build/m22/qt-overlay2/log) | [0 / 5.44 / 0](../../build/m22/boundary-overlay2/log) |
| 3 | [8 / 4.98 / 1](../../build/m22/system-overlay3/log) | [0 / 5.40 / 0](../../build/m22/qt-overlay3/log) | [0 / 5.44 / 0](../../build/m22/boundary-overlay3/log) |
| 4 | [8 / 5.61 / 1](../../build/m22/system-overlay4/log) | [0 / 5.01 / 0](../../build/m22/qt-overlay4/log) | [0 / 5.45 / 0](../../build/m22/boundary-overlay4/log) |
| 5 | [8 / 4.64 / 1](../../build/m22/system-overlay5/log) | [0 / 5.40 / 0](../../build/m22/qt-overlay5/log) | [0 / 5.44 / 0](../../build/m22/boundary-overlay5/log) |

All 15 overlays had 13 QtTest passes each. The system reports show
QQmlThread binding-list disposal and pooled runnable handoff, including
`blend_color_argb` job allocation and disposal. These frames identify
task storage. The session reports below also show pixel accesses.
[System overlay 1](../../build/m22/system-overlay1/report.240626)

| Group | CTest exit / seconds | Region | PNG | Session (seconds) | Launcher | Preview | Picker | Reports |
|---|---|---|---|---|---|---|---|---:|
| [System 1](../../build/m22/system-group1/log) | 8 / 65.43 | Fail | Fail | Fail (55.37) | Fail | Fail | Fail | 21 |
| [System 2](../../build/m22/system-group2/log) | 8 / 65.33 | Fail | Fail | Fail (55.00) | Fail | Fail | Fail | 21 |
| [System 3](../../build/m22/system-group3/log) | 8 / 65.17 | Fail | Fail | Fail (55.04) | Fail | Fail | Fail | 21 |
| [Qt 1](../../build/m22/qt-group1/log) | 8 / 106.64 | Pass | Fail | Timeout (90.01) | Pass | Pass | Fail | 9 |
| [Qt 2](../../build/m22/qt-group2/log) | 8 / 106.80 | Pass | Fail | Timeout (90.01) | Pass | Pass | Fail | 9 |
| [Qt 3](../../build/m22/qt-group3/log) | 8 / 106.60 | Pass | Fail | Timeout (90.01) | Pass | Pass | Fail | 9 |

In each system group, region, PNG and launcher had 14, 11 and 28
QtTest passes respectively. Preview had 12 passes and skipped
`selectedTextContrast` because the active style owns the selected
button treatment. Each of these processes wrote TSan reports. CTest
records failure without a numeric process exit. The picker test had
six passes and six failures. The six child exit mismatches match
the boundary cases above. The four error-path cases passed despite
reports from those children.

All three Qt groups had the same QtTest totals for region, PNG,
launcher, preview and picker as system, including the preview skip
and six picker exit mismatches. Region, launcher and preview passed
CTest without reports. PNG wrote one report per run after 11 passes.
The session deadline expired before the totals and cleanup.

### Session rows and recovery

I matched each `7:` result by function and full tag against the
[98-row inventory](../../build/m22/clean/datatags). I excluded the
unprefixed failure summaries and checked for duplicate and unknown
keys. Each group passed setup. The counts below exclude setup and
cleanup. A missing range refers to one-based inventory positions.

| Group | Passed | Failed | Missing | Cleanup |
|---|---:|---:|---|---|
| System 1 | 96 | 2 | None | Pass |
| System 2 | 96 | 2 | None | Pass |
| System 3 | 96 | 2 | None | Pass |
| Qt 1 | 66 | 1 | 68–98 | Absent |
| Qt 2 | 66 | 1 | 68–98 | Absent |
| Qt 3 | 66 | 1 | 68–98 | Absent |
| Boundary 1 | 60 | 1 | 62–98 | Absent |
| Boundary 2 | 60 | 1 | 62–98 | Absent |
| Boundary 3 | 60 | 1 | 62–98 | Absent |

The system groups exercised all 98 rows each. The union of missing
functions was empty, so the runner had no system selections. Every
system group failed `cliClipboard(copy)` on child exit 66 and
`editorInspectorSynchronizesVisualAndPreciseControls()` on title
line count 2 instead of 1 at [the assertion](../../tests/session_test.cpp).
The latter passed in boundary recovery. All three system groups
printed 98 passes and two failures including setup and cleanup.

All three Qt groups failed `cliClipboard(copy)` on child exit 66.
The last pass was `editorExportInFlight(crop)`. The missing rows
were `modal`, `failure` and `destroy` in that function, then
`saveDirectoryFallback`, all ten `editorOutputLifecycle` tags
and the final 17 rows listed above. The timeout log does not identify
the active tag. The [Qt recovery](../../build/m22/qt-recovery.log)
uses the same 17 functions as boundary recovery with the Qt
library, plugin and QML paths and the saved debug directory.

The [Qt matrix](../../build/m22/qt-recovery/matrix.json) matched
the saved tag inventory byte for byte. All 17 setup and cleanup
pairs passed. The runner exited 1. All 39 selected rows had
outcomes, so no automatic tag retries ran. The eight repeats were
`editorExportInFlight` from `unchanged` through `crop`. All eight
passed again. Of the 31 newly observed rows, 30 passed and the
[inspector](../../build/m22/qt-recovery/editorInspectorSynchronizesVisualAndPreciseControls/qt.log)
failed on the same line count as system. The test and wrapper exited
1 with no report. Eleven other functions exited 0 with no reports.

| Qt recovery function | QtTest rows passed | Test / wrapper exit | Report |
|---|---:|---|---|
| editorOutputLifecycle | 10 | 66 / 66 | [Three races and one use-after-free](../../build/m22/qt-recovery/editorOutputLifecycle/report.251212) |
| numberHighlightOnZoomedCroppedCanvas | 1 | 66 / 66 | [Lock inversion](../../build/m22/qt-recovery/numberHighlightOnZoomedCroppedCanvas/report.251612) |
| editorKeyboardHelp | 1 | 66 / 66 | [Lock inversion](../../build/m22/qt-recovery/editorKeyboardHelp/report.252045) |
| editorSavesOnlyOnRequest | 1 | 66 / 66 | [Lock inversion](../../build/m22/qt-recovery/editorSavesOnlyOnRequest/report.252083) |
| annotationBoxAtTwoHundredPercent | 1 | 66 / 66 | [Lock inversion](../../build/m22/qt-recovery/annotationBoxAtTwoHundredPercent/report.252119) |

The [coverage check](../../build/m22/coverage.log) reconciled
**98 distinct rows per configuration**. The system and Qt builds
each had 96 passes and two failures. Boundary had 97 passes and
one failure. No row lacks an outcome. The two configurations with
session timeouts required isolated runs for the later editor cases.
The CTest timeouts remain recorded separately.

### Report comparison

The [process check](../../build/m22/process-check.log) pairs each
report with the executable from its PID's maps. I checked the warning
PIDs, executable build IDs and mapped Qt, GLib and libdbus IDs in
the frames. The [stack comparison](../../build/m22/stacks.log) records
the offsets, per-process counts and representative access pairs.
The [system](../../build/m22/system-group1/maps),
[Qt](../../build/m22/qt-group1/maps) and
[boundary](../../build/m22/boundary-group1/maps) maps show these
library choices across the completed runs.

| Build | Qt 6.12.1 and Qt plugins | GLib 2.90.3 | libdbus |
|---|---|---|---|
| System | System | System | System |
| Qt | Instrumented | System | System |
| Boundary | Instrumented | Instrumented | Instrumented |

The system and Qt runs used the same system GLib and libdbus build
IDs. Qt and boundary used the same instrumented Qt IDs. Both GLib
files end in `0.9000.3`. The build header and system package version
confirm 2.90.3. The intended libraries matched. The Holonight QML
plugin came from the system install.

| Process and exercised case | System | Qt | Boundary |
|---|---|---|---|
| Screenshot CLI, `cliClipboard(copy)` | Lock cycle, event and condition accesses | Lock cycle | Lock cycle |
| Picker test and six failing children | Lock cycle in all seven, additional event and connection accesses | Lock cycle in all seven | Lock cycle in all seven |
| Picker children, five notification paths | Condition teardown in each | No matching report | No matching report |
| Picker child, cancel | Message destruction against string read | No matching report | No matching report |
| Session, `editorRemembersToolDefaults` | Worker pair and main-thread blends | No matching report | No matching report |
| Session, `editorCanvasIndicators` and `editorSavesOnlyOnRequest` | Image copies and worker accesses | Both ran in recovery without painter reports | Both ran in recovery without painter reports |
| Session, `editorOutputLifecycle` | String copy in save path | Three signal-vector races and one use-after-free in recovery | Three signal-vector races in recovery |
| Session, D-Bus thread | Lock cycle and condition teardown | Lock cycle in four isolated functions | Lock cycle in four isolated functions |

The process check covered 147 files with 1,750 warnings across the
15 overlays, nine groups, two completed boundary suites and both
recoveries. The interrupted suite and sandbox attempt remain separate.

The lock cycle recurred in all nine groups. The system libdbus
offsets `0x15ee3` and `0x17074` resolve to connection creation
and the disconnect path through
`_dbus_bus_notify_shared_connection_disconnected_unlocked`.
The instrumented library shows the same two paths. All three
configurations recorded the CLI exit 66 and the same six picker
child exits. The four remaining picker cases passed. The system
children also reported `dbus_connection_get_is_connected` and
queued-event accesses on those error paths.
[System CLI](../../build/m22/system-group1/report.242118) ·
[Qt CLI](../../build/m22/qt-group1/report.247201) ·
[Boundary CLI](../../build/m22/boundary-group1/report.159440)

The system session reports each show a worker pair writing the same
eight bytes in `BlendSrcGeneric::process` at `qdrawhelper.cpp:4259`.
The allocation stack names `editorRemembersToolDefaults` at
`session_test.cpp:1882`. Group 1 has T38 and T39 at
`0x7f0c634ced18` in a 1,632,400-byte allocation. Group 2 has T39
and T41. Group 3 has T38 and T39. The same reports include main
thread accesses through `QImage::copy` and blends. Group 1 also
names `editorColorDialogEditsSelectionAndRestoresFocus`. The worker pair
needs job identity and destination ranges to establish overlap.
[Group 1](../../build/m22/system-group1/report.241496) ·
[Group 2](../../build/m22/system-group2/report.243285) ·
[Group 3](../../build/m22/system-group3/report.244730)

Each system session report contains four `pthread_cond_destroy`
versus `pthread_cond_broadcast` warnings and four related frees
against `wakeAll`. Each CLI report for clipboard copy and each
of the five picker notification cases has one of each. The
system session stack identifies the QDBusConnection thread but
stops at `QWaitCondition` and the test metacall. The cancel
child shows `QDBusMessage::~QDBusMessage` freeing storage against
a QDBusConnection read in `QString::append`. The picker callback
signatures alone cannot identify a QVariant or byte-array access.
[Notification example](../../build/m22/system-group1/report.243184) ·
[Cancel example](../../build/m22/system-group1/report.243220)

The system PNG report in each group shows a `char16_t` copy at
Qt Core offset `0x2a6e3d` against a `QString` allocation in
`failedWriteAndDialogCancellationPreserveDestination`. The same
offset occurs in session during `Workflow::save` in
`editorOutputLifecycle`. The instrumented Qt reports instead show
`QThread::started` reaching `maybeSignalConnected` at
`qobject.cpp:468` against `resizeSignalVector` during
`QFileSystemModelPrivate::init`. The use-after-free pairs line
472 with `deleteOrphaned`. Both PNG and the isolated session
function exercise the file dialog. The [system PNG stack](../../build/m22/system-group1/report.241411)
ends at the copy and cannot establish the signal-vector access.
[Qt PNG stack](../../build/m22/qt-group1/report.246734) ·
[Boundary PNG stack](../../build/m22/boundary-group2/report.159838)

| PNG case | Group 1 | Group 2 | Group 3 |
|---|---|---|---|
| System | String copy | String copy | String copy |
| Qt | Race and use-after-free | Race and use-after-free | Race and use-after-free |
| Boundary | No report | Race and use-after-free | Race |

The dialog case passed in all nine groups. The Qt and boundary
session recovery stacks also reach `Workflow::save` at line 1096.
The grouped Qt and boundary sessions stopped before this function.
The absence of a grouped session report there gives no evidence
about the unexecuted save cases.

### Painter investigation

The [saved worker pairs](../../build/m22/painter/target.log) all wrote
eight bytes at offset `0x5ed18` in the 1,632,400-byte allocation from
`editorRemembersToolDefaults` at line 1882. Both stacks resolve through
`memcpy` to `BlendSrcGeneric::process` at line 4259 in the [system Qt
offsets](../../build/m22/offsets.log). With the traced 770 × 530 RGB32
geometry and 3,080-byte stride, that offset starts at pixel (74, 126).

From the component root, the [build script](../../build/m22/painter/build.py)
recovered the [compile and link commands](../../build/m22/painter/commands)
from Ninja. It added the original source directory for quoted includes,
compiled a [private copy](../../build/m22/painter/qdrawhelper.cpp) and
substituted only its object at link time. The [runner](../../build/m22/painter/run.py)
used the saved Qt build, plugin and QML paths, debug directory, private
D-Bus and offscreen platform. The seven session process maps identify
the private QtGui with build ID `632d4b361a7d52da86c7f865ee26353c96bfc273`,
the saved Qt libraries and system GLib and libdbus. The [analysis log](../../build/m22/painter/results.log)
lists the mapped paths and build IDs. The replay map sampler followed
the session executable only. Four child processes produced traces without
their own maps.

```sh
python3 build/m22/painter/build.py
python3 build/m22/painter/run.py parallel1 parallel2 parallel3 serial1 serial2 serial3
python3 build/m22/painter/run.py replay
python3 build/m22/painter/target.py
python3 build/m22/painter/analyze.py
```

Each isolation used `tests/tsan/session_matrix.py` with
`--function editorRemembersToolDefaults --function-timeout 120`.
Only the serial runs set `QT_NO_GUI_THREADPOOL=1`. The runner,
debugger and test all exited 0 in every attempt. Setup, the selected
function and cleanup passed each time. No retries, timeouts or TSan
reports occurred.

| Attempt | Parallel PID | Serial PID | Matched | Parallel only | Serial only | Different |
|---|---:|---:|---:|---:|---:|---:|
| [Parallel 1](../../build/m22/painter/parallel1/matrix.json) · [Serial 1](../../build/m22/painter/serial1/matrix.json) | 255004 | 255352 | 111 | 0 | 0 | 0 |
| [Parallel 2](../../build/m22/painter/parallel2/matrix.json) · [Serial 2](../../build/m22/painter/serial2/matrix.json) | 255155 | 255392 | 111 | 0 | 0 | 0 |
| [Parallel 3](../../build/m22/painter/parallel3/matrix.json) · [Serial 3](../../build/m22/painter/serial3/matrix.json) | 255252 | 255558 | 111 | 0 | 0 | 0 |

The [trace](../../build/m22/painter/trace.inc) records each job by
process, caller and sequence. Workers wrote to separate segment storage
and timestamped completion before countdown. The caller collected
segments and output after the existing latch wait. Each parallel run
had three pooled jobs with four segments each and 108 inline jobs.
Each serial run had 111 inline jobs on the caller. All six captured
2,290 direct raster ranges each. No temporary-buffer stores occurred.

The [analyzer](../../build/m22/painter/analyze.py) checked completion
markers, span coverage, segment boundaries, worker identities and
every cross-segment byte intersection. It matched geometry, format,
composition, source type, alpha, ordered spans, coverage, fetched
source pixels and initial destination bytes. All 333 matched outputs
agreed across active row bytes with stride padding excluded.

Isolation missed the reported worker pair. The [single parallel replay](../../build/m22/painter/replay.log)
used `ctest --preset tsan --test-dir build/m22/qt -V -R '^session$'`.
CTest exited 8 at 90.01 seconds with 59 passes and one failure.
`cliClipboard(copy)` observed child exit 66. The [child report](../../build/m22/painter/replay/report.255727)
contains a lock-order inversion. The target passed and the last pass
was `editorSaveDuringEdit`. The timeout left the session exit unknown.
All 703 saved jobs had complete records, including 683 from session
PID 255438 and 20 from children. The replay contained 82 pooled and
621 inline jobs with 34,126 direct ranges. The timeout leaves later
work and any unfinished job unobserved.

**No cross-segment intersections appeared in any recorded job.**
In all three parallel attempts, jobs 77 and 90 wrote the same eight
bytes at the target offset with different workers. In the [replay](../../build/m22/painter/replay.jsonl),
jobs 96, 149 and 162 used base `0x7f1f9da70000` and workers 255678,
255817 and 255681 respectively. Segment zero covered those bytes
each time. Each preceding latch wait finished before the next job
started. This establishes address reuse across successive jobs in the
traces. No traced session produced a matching TSan pair. The original
system reports lack job IDs, so their ordering remains unresolved.

### Direct system PNG and ordinary suite

The [direct system run](../../build/m22/png-direct/system1/status.json)
of `build/m22/system/tests/png-output-test` used the offscreen platform,
empty platform theme and `halt_on_error=0`. PID 4612 exited 66 after
[11 passes](../../build/m22/png-direct/system1/qt.log). The [report](../../build/m22/png-direct/system1/report.4612)
repeats the copy at Qt Core offset `0x2a6e3d` against the QString
construction at `png_output_test.cpp:94`. This confirms the system
process exit for this run. The earlier boundary group exits remain
unknown.

[`task test`](../../build/m22/ordinary-check.log) passed all 12 targets
in 78.00 seconds, including session. The instrumented inspector
failure at `session_test.cpp:3908` remains under investigation.

The [focused inspector](../../tests/session_test.cpp#L3908) ran in
`build/dev/tests` with the private test bus, offscreen platform, empty
platform theme and hover enabled. The [default style](../../build/m22/inspector-default.log)
passed. [Fusion](../../build/m22/inspector-Fusion.log) and [Basic](../../build/m22/inspector-Basic.log)
each produced two lines for Annotation Box and exited 1. This reproduces
the [earlier layout issue](2026-12-26-launcher-editor-interaction-states.md)
without TSan. The inspector failure depends on layout and style.
The exact font metrics and available width in the two instrumented
failures remain unknown. A separate UI change would need to check
the title's implicit width against the space left by the icon,
spacing and shortcut in [EditorProperties](../../apps/screenshot/EditorProperties.qml).

### D-Bus trace matrix

The [private runner](../../build/m22/dbus/run.py) uses the
[session matrix](../../tests/tsan/session_matrix.py) with a
[GDB probe script](../../build/m22/dbus/watch_session.py) and a fresh
fixture bus for each case. From the component root, run
`python3 build/m22/dbus/run.py copy.NEW cancel.NEW success.NEW early-response.NEW no-notification-service.NEW notification-rejected.NEW notification-timeout.NEW`
with an unused suffix and access to private sockets, process maps and
debugging of child processes. The scripts use the saved system build
and offline debug directory. The probes check each mapped executable
and the Core, DBus and libdbus build IDs against the [inventory](../../build/m22/identity.log)
and require matching local debug files for the libraries. All 19
completed parent and child pairs mapped all four objects. Each folder
contains the process status, maps, QtTest output, debugger stacks,
trace and reports named by PID. The [analysis](../../build/m22/dbus/analysis.log)
uses [this script](../../build/m22/dbus/analyze.py) to compare hook
counts, accesses and object lifetimes.

Each entry gives **test / child exit** and **test / child warning
counts**. All 19 completed attempts passed setup and cleanup and
failed the selected row. The 16 clipboard and picker exit comparisons
observed child exit 66. The three notification timeout attempts
failed the original 5-second state check before the exit comparison.
The child still exited 66 in each. The two debugger timeouts reached
setup only. Both used the original 45-second limit.

| Case | Attempt 1 | Attempt 2 | Attempt 3 |
|---|---|---|---|
| Clipboard copy | [1/66 · 0/7](../../build/m22/dbus/copy.1/result.json) | [1/66 · 0/7](../../build/m22/dbus/copy.2-retry/result.json) | [1/66 · 0/7](../../build/m22/dbus/copy.3/result.json) |
| Success | [66/66 · 6/7](../../build/m22/dbus/success.1/result.json) | [66/66 · 6/7](../../build/m22/dbus/success.2/result.json) | [66/66 · 6/7](../../build/m22/dbus/success.3/result.json) |
| Early response | [Timeout · 4/0](../../build/m22/dbus/early-response.1/result.json) | [66/66 · 6/7](../../build/m22/dbus/early-response.2/result.json) | [66/66 · 7/7](../../build/m22/dbus/early-response.3/result.json) |
| Missing notification service | [66/66 · 7/4](../../build/m22/dbus/no-notification-service.1/result.json) | [66/66 · 6/5](../../build/m22/dbus/no-notification-service.2/result.json) | [66/66 · 6/5](../../build/m22/dbus/no-notification-service.3/result.json) |
| Notification rejected | [Timeout · 0/0](../../build/m22/dbus/notification-rejected.1/result.json) | [66/66 · 6/8](../../build/m22/dbus/notification-rejected.2/result.json) | [66/66 · 6/7](../../build/m22/dbus/notification-rejected.3/result.json) |
| Notification timeout | [66/66 · 6/8](../../build/m22/dbus/notification-timeout.1/result.json) | [66/66 · 6/8](../../build/m22/dbus/notification-timeout.2/result.json) | [66/66 · 6/8](../../build/m22/dbus/notification-timeout.3/result.json) |
| Cancel | [66/66 · 7/6](../../build/m22/dbus/cancel.1/result.json) | [66/66 · 6/5](../../build/m22/dbus/cancel.2/result.json) | [66/66 · 6/6](../../build/m22/dbus/cancel.3/result.json) |

The [initial copy.2 launch](../../build/m22/dbus/copy.2/debugger.log)
exited 127 before the bus started because the sandbox denied the socket.
The replacement used private socket access. Early response attempt 1
lost the debugger thread lookup after the child executable mapped.
Rejection attempt 1 lost register access before a child mapping.
The exits are unknown in both cases. The first seven traces came from
the saved work directory. The subsequent runs used the same probes.

The runner originally included the trailing QtTest timeout explanation
in the first two notification timeout tags. I changed the result
pattern to stop at the closing delimiter before diagnostic text.
Replaying the saved logs recovered both failed rows. The third run
also used the original pattern because its runner was already loaded.
The raw results retain those parsing errors. The failure messages
estimated 5150, 5400 and 5300 ms respectively. The extra tracing time
can affect these waits. The tests retain their original limits.

### Pending calls and conditions

The completed traces contain 17 picker `PickColor` calls and 16
`Notify` calls including the three clipboard children. Each picker
received a `QDBusObjectPath` reply. The response contained a uint and
a QDBusArgument. The three cancels returned code 1 and stopped before
notification. The other 14 responses returned code 0. Five notifications
returned a uint. Eleven returned error strings for an absent service,
rejection or timeout. The [picker](../../apps/color-picker/main.cpp#L100)
uses a watcher for each pending call. The [test fixture](../../tests/color_picker_test.cpp#L210)
checks the child's process state and exit.

For all 33 calls I matched the pending object and the condition
allocation by PID, address and allocation sequence. The wait object
is at call + 80. Its 96-byte block contains a mutex at offset 0 and
the condition at offset 40. Every trace showed initialization, reply
assignment, broadcast, mutex unlock, connection reference drop,
watcher release, destruction and free. The final watcher drop saw
one reference and the destructor saw zero. The watcher can receive
the finished event before the broadcast. The connection still owns
a reference through the unlock.

**13 notification pairs** matched the condition address and block
in the same process. This covers all three copies, all three successes,
both completed early responses, both rejections and all three timeout
cases. The missing-service children also completed the sequence
without this pair. The [copy report](../../build/m22/dbus/copy.1/report.264394)
and [debugger stacks](../../build/m22/dbus/copy.1/debugger.log)
show the allocation, broadcast and destruction paths through
`QWaitCondition`, `processFinishedCall` and the watcher destructor.
In [the trace](../../build/m22/dbus/copy.1/trace.jsonl) PID 264394
allocated block `0x721800002400` at event 522. Thread 264468
broadcast at 564, unlocked at 565 and released the connection
reference at 574. The main thread dropped the watcher at 579,
destroyed the condition at 617 and freed the block at 628. The
eight-byte access at `0x721800002428` and one-byte access at
`0x721800002400` match the two warnings. The [saved notification](../../build/m22/system-group1/report.243184)
has the same Qt Core offsets `0x379fac/0x37a083` and
`0x379fbd/0x37a068`. The earlier saved reports lack allocation IDs.

The order and the absence of matching warnings with instrumented
Qt support an **instrumentation limitation** around Qt reference
counting. The GDB stop order alone cannot prove synchronization.
The picker test process also has a separate wait-side warning
at `0x37a320` against mutex destruction. This occurs in 16 completed
parents. Its wait path needs its own acquisition and release probes.

### Message storage

The probes captured the private message pointer, reference count,
argument list, inline and shared QVariant storage, and array headers
and active ranges for strings and byte arrays. The [cancel child](../../build/m22/dbus/cancel.1/report.264079)
read eight bytes at `0x721400000830` on thread 264085. The [trace](../../build/m22/dbus/cancel.1/trace.jsonl)
shows two copies at events 743 and 754 from the 60-byte UTF-16
interface field `org.freedesktop.portal.Request`. The same private
message passed through signal handling, delivery and `response`.
The main thread released its final reference at 873 and freed
the header at `0x721400000820` at 883. The reported range starts
16 bytes into that allocation. All three cancels and both completed
early responses matched the same interface field. The early response
traces reused the address. Only copies after the preceding free
counted for the final allocation. The [saved cancel](../../build/m22/system-group1/report.243220)
shares offsets `0x64a6d/0x2a7543`. The two reads in each lifetime
leave the exact read instance ambiguous.

Three picker **test processes** reported a QVariant destructor
against an atomic QString decrement during fixture cleanup.
The [focused cancel retry](../../build/m22/dbus/cancel.focus/result.json)
matched [both accesses](../../build/m22/dbus/cancel.focus/report.8341)
in [the trace](../../build/m22/dbus/cancel.focus/trace.jsonl).
PID 8341 freed an earlier allocation at event 1285. In the next
lifetime the main thread dropped the reference at 1392 with count
two. Thread 8636 released the last reference at 1395 with count
one. The eight-byte free and four-byte atomic write share header
`0x721400000780`. The argument was the QString
`org.freedesktop.Notifications` in `ReleaseName`, from
[fixture cleanup](../../tests/color_picker_test.cpp#L179).
The [early response](../../build/m22/dbus/early-response.focus/result.json)
and [missing service](../../build/m22/dbus/no-notification-service.focus/result.json)
retries also exited 66 in parent and child. Neither repeated the
parent QVariant report. Their original reports identify the same
QString, with the earlier decrement visible only in the TSan stack.

The observed ownership and instrumented comparisons support a
**visibility gap** at the Qt handoff for these strings. No matching
byte-array access appeared. The probes do not decode nested
QDBusArgument or QVariantMap storage. The [saved notification](../../build/m22/system-group1/report.243184)
also contains a separate queued-event relocation at `0x2b0c20`.
The [symbolized offset](../../build/m22/offsets.log) identifies
`QPostEvent` storage. A picker callback in the stack alone cannot
establish ownership of an argument buffer.

### Classification and verification

- **Dependency defects.** The Qt signal vector race and premature
  reclamation recur in the instrumented file dialog and standalone
  model. The libdbus lock cycle recurs in all 35 completed processes
  with reports. The [copy cycle](../../build/m22/dbus/copy.1/report.264394)
  connects library offsets `0x15ee3` and `0x17074`. This is a lock
  ordering warning, separate from the condition and queued-event
  accesses. No deadlock was observed.
- **Instrumentation limits.** The [prior investigation](2026-12-18-tsan-dependencies.md)
  traced the Qt queue, binding initialization, pool handoff and
  directory listing paths. The current comparisons support those
  classifications. The [isolated inspector](../../build/m22/control-editorInspectorSynchronizesVisualAndPreciseControls/matrix.json)
  passed all three checks and exited 66 with the same binding
  initialization offsets. The style-dependent title wrap warrants
  a separate layout review. No application concurrency defect was
  established.
- **Runner checks.** Replaying all 21 logs against expected tags
  recovered the three timeout failures. The [shutdown control](../../build/m22/control-after/matrix.json)
  passed all three rows with exit 0. The [clipboard control](../../build/m22/control-cliClipboard/matrix.json)
  recorded all four rows, one failure and a child report. The
  runner returned 1 for both failing controls. The test assertions,
  child checks and standard deadlines remain in force.
- **Standard gate.** [`CC=clang CXX=clang++ task test:tsan`](../../build/m22/standard-gate.log)
  rebuilt the default preset. CTest exited 8 and Task exited 201.
  Only CLI passed. The 22 reports contained 92 race warnings,
  17 thread leaks and seven lock inversions. Session stopped at
  `capabilities(labwc)` after the child exited 66. Six picker
  rows also failed. The standard session binary exports
  `__tsan_init` but lacks the clockjoin interceptor verified in
  the comparison builds. Keep these results separate. The ordinary
  suite passed all 12 targets. **TSan qualification remains open.**

### Reproducible follow-up

- For the original painter pair, run
  `python3 build/m22/painter/run.py parallel4` with an unused tag
  and the saved private QtGui. Capture the worker IDs, write ranges and job IDs in
  the process that reports the pair. The existing replay finished
  recording before the session deadline and missed the pair.
- For the remaining D-Bus gaps, use the private runner with a fresh
  suffix. Add probes around `QWaitCondition::wait` and its mutex
  operations in the test parent. Capture the nested argument
  storage and array copies at marshal and decode. Match each
  report to a single allocation lifetime before attributing it.
- Repeat the grouped suites after dependency or runtime changes
  and rerun the separate standard gate. Keep the missing exits
  and debugger interruptions in the original evidence.

The local Markdown link checks, Python syntax checks, whitespace
checks and `git diff --check` passed. The investigation meets the
roadmap exit criterion with the unresolved evidence recorded above.
