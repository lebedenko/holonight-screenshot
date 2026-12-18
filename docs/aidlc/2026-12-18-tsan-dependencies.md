# Investigate remaining ThreadSanitizer reports

Status: Verified

## Inception

Compare the [isolated runtime](2026-12-17-tsan-runtime.md) with matching
instrumented dependencies, starting with overlay. Keep production changes,
fixes and release configuration outside this review.

### Acceptance criteria

- [x] Reproduce the diagnostic environment locally and verify loaded code and join controls.
- [x] Classify every baseline family by synchronization evidence or identify a concrete blocker.
- [x] Verify all overlay scenarios five times, affected groups three times,
      two full TSan suites and 11 ordinary tests without weakening checks.

## Construction

- [x] Preserve runner status across debugger attachment and sample child libraries.
- [x] Time individual session functions and repeat both standalone reproducers five times.
- [x] Build Qt 6.12.1 and Screenshot under build/ with the validated runtime.
- [x] Compare queues, pixels, discovery, dialog, bindings and DBus lifetimes.
- [x] Trace remaining external boundaries with matching GLib and libdbus.

## Verification and handoff

### Reproduction

Use the [runtime recipe](2026-12-17-tsan-runtime.md#reproduction) through
the probes (Clang 23.1.7, compiler-rt 60cd43d2cecff2b9ca9bf6c45bccadb878f545d7).
Run from the component root on Arch x86-64 with matching Qt host tools.
Use host Qt generators and the already installed Holonight style. Instrumented shared objects
resolve sanitizer calls from the executable, hence the linker settings.
Qt rewrites optimization flags (Core uses -O3). Use a fresh ignored directory.

```bash
set -eu
mkdir -p build/tsan-deps
cd build/tsan-deps
for m in qtbase qtdeclarative qtsvg; do
  curl -fsSLO "https://download.qt.io/archive/qt/6.12/6.12.1/submodules/$m-everywhere-src-6.12.1.tar.xz"
done
curl -fsSLO https://download.gnome.org/sources/glib/2.90/glib-2.90.2.tar.xz
curl -fsSLO https://dbus.freedesktop.org/releases/dbus/dbus-1.16.6.tar.xz
sha256sum -c <<'HASHES'
b22886548ec21a2a8347b47f32f0b97ec911c4cac86c421dc1e9ac52ed4d354a  dbus-1.16.6.tar.xz
edf473b4f5ee70a31d2410622ee605dc4a2c8c46dbc0ec53c9abbaf3960232fd  glib-2.90.2.tar.xz
cd837bb9fd631e20439a04eaa0c2f252f19ad92fdf5adf10229d0fbc2fab2d53  qtbase-everywhere-src-6.12.1.tar.xz
91853e52d7ba958bfd85ea46b5efcf4a3b28b02e7bcd0e7c97a7b797ed6d1ecc  qtdeclarative-everywhere-src-6.12.1.tar.xz
6a7157a9a0556a129ae6582c7fbe57a0d6c0b83083cfcbd38d5d4a93b30c46e1  qtsvg-everywhere-src-6.12.1.tar.xz
HASHES
for f in *.tar.xz; do tar xf "$f"; done
d=$PWD
export CC=clang CXX=clang++
for m in qtbase qtdeclarative qtsvg; do
  cmake -G Ninja -S "$m-everywhere-src-6.12.1" -B "$m" \
    -DCMAKE_INSTALL_PREFIX="$d/qt" -DCMAKE_PREFIX_PATH="$d/qt" \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF \
    -DCMAKE_C_FLAGS_RELWITHDEBINFO="-O1 -g1 -DNDEBUG -fsanitize=thread -fno-omit-frame-pointer" \
    -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O1 -g1 -DNDEBUG -fsanitize=thread -fno-omit-frame-pointer" \
    -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread -resource-dir=$d/../runtime-check/resource -fuse-ld=lld" \
    -DHAVE_DASH_DASH_NO_UNDEFINED=OFF -DQT_HOST_PATH=/usr -DQT_FORCE_FIND_TOOLS=ON -DQT_BUILD_TOOLS_BY_DEFAULT=OFF
  cmake --build "$m" -j14
  cmake --install "$m"
done

ln -s /usr/lib/qt6/qml/Holonight "$d/qt/qml/Holonight"
uv venv env
uv pip install --python env/bin/python meson==1.12.1
export CFLAGS="-fno-omit-frame-pointer" LDFLAGS="-resource-dir=$PWD/../runtime-check/resource"
for m in glib dbus; do
  set --
  if test "$m" = glib; then set -- -Dintrospection=disabled -Dtests=false; fi
  env/bin/meson setup "$m" "$m"-[0-9]*/ --prefix="$PWD/external" --wrap-mode=nofallback -Db_sanitize=thread -Db_lundef=false --buildtype=debugoptimized "$@"
  ninja -C "$m" -j4 $(ninja -C "$m" -t targets all | awk '/^(glib|gobject|gmodule|gio|dbus)\/lib.*\.so\.[0-9.]+: .*LINKER/ {sub(":","",$1);print $1}')
done
unset CFLAGS LDFLAGS
cd ../..
d=$PWD/build/tsan-deps
r=$PWD/build/runtime-check
clang++ -resource-dir="$r/resource" -fsanitize=thread -g -fno-omit-frame-pointer \
  -I"$d/qt/include" -I"$d/qt/include/QtCore" tests/tsan/qthread_wait.cpp \
  -L"$d/qt/lib" -Wl,-rpath,"$d/qt/lib" -lQt6Core -o "$d/wait"
"$r/join" --plain
"$r/join"
"$d/wait"
nm -D "$d/wait" | grep pthread_clockjoin_np
ldd "$d/wait" | grep Qt6Core
flags="-fsanitize=thread -resource-dir=$PWD/build/runtime-check/resource"
for build in app boundary; do
  if test "$build" = boundary; then
    flags="$flags -Wl,--no-as-needed,-rpath,$d/glib/glib:$d/dbus/dbus $d/glib/glib/libglib-2.0.so $d/dbus/dbus/libdbus-1.so -Wl,--as-needed"
  fi
  cmake --preset tsan -B "$d/$build" -DCMAKE_PREFIX_PATH="$d/qt" \
    -DQT_HOST_PATH=/usr -DQT_FORCE_FIND_TOOLS=ON -DCMAKE_EXE_LINKER_FLAGS="$flags"
  cmake --build "$d/$build" -j12
done
```

The boundary build links both libraries into the executables explicitly.
This lets the uninstrumented bus daemon and external helper programs use
their own system libraries. Use a separate Bash shell for the following
runs with local sockets. Keep individual exit statuses and logs even on
failure. LD_LIBRARY_PATH is needed for LayerShellQt's indirect dependency
on Qt WaylandClient.

```bash
d=$PWD/build/tsan-deps
export LD_LIBRARY_PATH="$d/qt/lib" QT_PLUGIN_PATH="$d/qt/plugins" QML_IMPORT_PATH="$d/qt/qml"
run() {
  python3 scripts/run-tsan.py --test-dir "$d/$1" -V "${@:2}"
}
for i in {1..5}; do run app -R '^region-overlay$'; done
for i in {1..3}; do run app -R '^(region|png-output|session|launcher|region-preview|color-picker)$'; done
for i in {1..3}; do run boundary -R '^(session|color-picker)$'; done
for i in {1..2}; do run boundary; done
```

### Private D-Bus connection

[Standalone probe](../../tests/tsan/dbus_private.c) outside CTest, using
the fixture bus with local sockets. No Qt or Screenshot is involved.

```bash
d=$PWD/build/tsan-deps
clang -resource-dir="$PWD/build/runtime-check/resource" -fsanitize=thread -g -fno-omit-frame-pointer tests/tsan/dbus_private.c $(pkg-config --cflags --libs dbus-1) -Wl,-rpath,"$d/dbus/dbus" -o "$d/private" &&
dbus-run-session --config-file=tests/fixtures/dbus-session.conf -- "$d/private"
```

libdbus 1.16.6 returned 66 with one inversion. Omitting dispatch returned
zero. This follows Qt's qdbusconnectionmanager.cpp private session open
and qdbusintegrator.cpp:1129–1132 close and drain. In dbus-bus.c,
internal_bus_get holds the bus lock through line 477 while
_dbus_connection_new_for_transport takes the new connection lock
(dbus-connection.c:1369). Dispatch after close holds the connection
lock through notify_disconnected_unlocked (4228), which takes the bus
lock at dbus-bus.c:394 even for private connections. Both edges occur
on the same thread. The first precedes publication and the private
connection is never in bus_connections. This confirms a dependency
lock-order diagnostic. It does not prove concurrent deadlock. Upstream
review should check whether private disconnect needs shared-cache
invalidation and assess shared connections separately.

### Synchronization evidence

Paths below refer to qtbase 6.12.1 under src unless otherwise indicated.
Counts refer to the prior isolated run and include repeated operations.

- **Pool tasks and runnable destruction** (overlay, region, session).
  corelib/thread/qthreadpool.cpp:525 locks the manager mutex for start
  and enqueue. The worker takes it at 66, removes work under that lock,
  unlocks to run the task and deletes the auto-delete runnable after run
  at 93. The producer transfers ownership on submission. Worker deletion
  need not precede the caller's next paint.
- **Pixel access** (region transforms and software painting).
  gui/image/qimage.cpp:5419 and 5909 split rows, and
  gui/painting/qdrawhelper.cpp:3995 splits contiguous span ranges.
  Each task finishes its segment before counting down. The caller waits
  before returning to the next blend or copy. corelib/thread/qlatch_p.h
  uses release subtraction and acquire observation of zero, including
  QtTsan annotations for waiting. This orders successive jobs. It would
  not protect overlapping spans within one job.
- **Binding lists** (launcher, preview, overlay, session and children).
  QObject::moveToThread (corelib/kernel/qobject.cpp:1779) checks binding
  status and adds a pending object if needed. corelib/thread/qthread.cpp:736
  locks the thread mutex for insertion and rechecks inside the helper.
  QThread::exec takes that mutex before installing the status and clearing
  the list at 684. The fast check reads an atomic tag, not the list contents.
- **Discovery** ([queued callback](../../src/capture/capture_session.cpp#L514)).
  The worker captures the result by value. corelib/kernel/qmetaobject.cpp:1748
  moves the callable into a posted event. qcoreapplication.cpp:1663–1691
  locks the receiver queue to insert it. The owner takes that mutex at
  1790 before removing the event and unlocking for delivery and disposal
  at 1912–1918. That handoff publishes both pointer and payload. The later
  [shutdown wait](../../src/capture/capture_session.cpp#L356) keeps State
  alive until the worker stops.
- **Probe shutdown**. GLib 2.90.2 glib/gmain.c:720 creates the context
  wakeup before Qt registers the loop. corelib/kernel/qeventloop.cpp:141–162
  pushes the loop under the thread mutex. QThread::exit (qthread.cpp:778)
  takes the same mutex before interrupting registered loops. This orders
  eventfd creation before qeventdispatcher_glib.cpp:567 calls
  g_main_context_wakeup. An early quit with no loop skips that interrupt.
- **Dialog cancellation**. gui/itemmodels/qfileinfogatherer.cpp:153
  pushes path and file list under mutex. Lines 333–345 take the same
  mutex and copy both into local values before popping and unlocking.
  The worker owns its QString reference while gathering. The original
  truncated memcpy stack identifies string growth but lacks the caller.
- **DBus delivery and teardown**. dbus/qdbusintegrator.cpp:2714 forwards
  delivery events through the same locked post queue, ordering message,
  slot and argument construction before delivery and event destruction.
  processFinishedCall holds call->mutex while setting the reply and waking
  waiters at 1934. It drops its reference after unlocking. The waiter
  (dbus/qdbuspendingcall.cpp:200–207) locks that mutex even on the already
  finished path. This protects that condition's lifetime. The baseline
  pthread_cond_destroy stack alone cannot identify every condition owner.

### Qt signal vector race

[Minimal Qt-only reproducer](../../tests/tsan/filesystem_model.cpp).
No dialogs, file operations, Screenshot code or test framework required.
Repeat to vary thread scheduling. Five consecutive runs exited 66 with
both a race and a heap-use-after-free report. An earlier run reported
only the race.

```bash
d=$PWD/build/tsan-deps
clang++ -resource-dir="$PWD/build/runtime-check/resource" -fsanitize=thread -g -fno-omit-frame-pointer \
  -I"$d/qt/include" -I"$d/qt/include/QtCore" -I"$d/qt/include/QtGui" \
  tests/tsan/filesystem_model.cpp -L"$d/qt/lib" -Wl,-rpath,"$d/qt/lib" -lQt6Gui -lQt6Core -o "$d/model"
QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= "$d/model"
```

QFileInfoGatherer starts its thread in its constructor
(gui/itemmodels/qfileinfogatherer.cpp:61). QFileSystemModelPrivate
creates it at qfilesystemmodel.cpp:2128 and then connects four signals
in init. On the main thread, corelib/kernel/qobject_p_p.h:185–210
copies or constructs connection lists, publishes a new vector with
storeRelease and retires the old one. On the worker, QThread::started
enters doActivate and calls maybeSignalConnected **before** acquiring
the ConnectionDataPointer (qobject.cpp:4334 vs 4349). The relaxed
vector load at 464 does not acquire publication before the first
list read at 468. The subsequent count check reloads the vector but
the lookup at 472 still uses the original pointer. Model teardown can
reclaim a retired vector via deleteOrphaned (414) before the private
destructor waits for the gatherer (qfilesystemmodel.cpp:2137).

This confirms a Qt synchronization defect. A TSan free/read report
does not establish that a particular run dereferenced freed memory in
wall-clock order. Ask QtCore maintainers to review acquisition and
lifetime protection across the fast check, including whether both
bounds and lookup use the same snapshot. Keep this separate from the
earlier QString payload report.

### Completion run, 18 December

**No application defect confirmed.** Verification covers the investigation.
Both fully instrumented suites failed. Keep asynchronous PNG export separate.
The current tests do not establish safety for a renderer or image shared with
a new writer. Give that worker an owned snapshot, keep edits and UI callbacks
on the owner thread, and test cancellation, close and completion ordering
while a write is in flight. The Qt dialog race can still affect those tests.

#### Environment and collection

Both `ninja -C "$d/app" -n` and the boundary equivalent reported no work.
Reused the builds and probes above. The new ignored directory
`build/tsan-review` contains results, per-run logs and maps, timings,
individual QtTest output and process reports. Earlier logs are intact.
Use the run loop above for CTest in a shell without errexit.
For each invocation use `time run ...` followed by `echo "$?"`.
For the probes repeat the model and private bus commands above five
times each under the same timing and status collection. The app and boundary
runs used separate build trees concurrently, so timings include contention.

The old watcher replaced itself with GDB and lost the runner status.
The local replacement waits for the runner. Initial sibling attachments
failed under ptrace scope 1 (first app group and first two boundary groups).
For the remaining runs GDB itself spawned the runner via Python, attached
once per session at 80 s, ran `thread apply all bt 30`, detached and
exited with the runner status. A no-match control with `--no-tests=error`
returned 8. No changes to system settings or committed deadlines.

Sampled executable mappings under /proc every 50 ms by following descendants.
Both configurations loaded local Qt 6.12.1, including in observed Screenshot
and picker children. The app build used /usr/lib GLib 2.90.2 and libdbus
1.16.6. Boundary used glib/glib/libglib-2.0.so.0.9000.2 and
dbus/dbus/libdbus-1.so.3.38.5 from the local builds. Sampling can miss
short processes. The installed Holonight style remains uninstrumented.
`nm -D` showed the clockjoin interceptor in both sets of tests and apps.
`LD_DEBUG=bindings "$d/wait"` showed QtCore resolving it to the executable,
then the interceptor resolving libc. Plain join, clockjoin and wait returned
0 in 0.031, 0.020 and 0.049 s respectively. Both joins succeeded twice.

#### Matrix

Times are wall seconds including runner overhead. Counts include repeated
reports from children. QtTest row counts include init and cleanup and
exclude duplicate CTest failure output. R, F and L denote data race,
heap-use-after-free and lock-order inversion respectively.

| Run in order | Exit | Seconds | Completed rows and reports |
| --- | --- | --- | --- |
| Qt model ×5 | 66 each | 1.217, 1.201, 1.082, 1.079, 1.065 | 1R, 1R, 2R+1F, 1R, 1R |
| Private bus ×5 | 66 each | 0.448, 0.341, 0.356, 0.359, 0.343 | 1L each |
| Qt overlay ×5 | 0 each | 10.22, 9.15, 9.38, 9.39, 9.78 | 12/12 each, clean |
| Qt six-test group ×3 | 8 each | 116.71, 103.87, 103.17 | session 53, 52, 52 of 67. Launcher 17, 21, 21 of 21. 5L each plus 1R, 1R+1F, none |
| Boundary session and picker ×3 | 8 each | 93.02, 93.15, 95.37 | session 50, 47, 53. 5L each plus 1R in third |
| Boundary full ×2 | 8 each | 132.93, 136.71 | session 54, 48. 2R+1F+5L, 1R+1F+5L |
| Ordinary `task test` | 0 | 66.55 | 11/11 including session in 34.64 s |

Region 14, PNG 7 and preview 7 passed their QtTest rows in all applicable
runs. Both full runs also passed capture 11, CLI (CMake), grim 18, launcher
21, editor 45 and overlay 12. PNG exited unsuccessfully after its assertions
in both full runs. Session always timed out, with cliClipboard(copy) already
failed. Picker always finished 6 passed and 3 failed (success, early-response,
cancel). All four comparisons saw child exit 66. PID matching in the maps
and reports gives one inversion each in the Screenshot child, picker test
and three normally exiting picker children. The other picker scenarios
stop at the modal error dialog and do not exercise normal teardown.

Compare [system baseline B](2026-12-17-tsan-investigation.md) (0/11,
71R, 14 leaks, 4L, four registry assertions) and the
[replacement runtime](2026-12-17-tsan-runtime.md) (4/11, 407R, 6L).
With instrumented Qt the six-test runs retained only the signal-vector
and lock families. Instrumenting GLib and libdbus preserved those families
and resolved the lock frames. Both full runs passed 8/11. Counts are
coverage-dependent, particularly with session interrupted.

#### Session and timeout evidence

After exporting the paths above, run the binary directly outside CTest
with local sockets. Keep TSan logs separate so child stderr stays usable.

```bash
o=$PWD/build/tsan-review
mkdir -p "$o"
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= QT_QUICK_CONTROLS_HOVER_ENABLED=1
exe=$d/boundary/tests/session-test
time TSAN_OPTIONS="halt_on_error=0:log_path=$o/complete.report" "$exe"
"$exe" -functions | while read -r fn; do
  fn=${fn%()}
  time TSAN_OPTIONS="halt_on_error=0:log_path=$o/$fn.report" "$exe" "$fn"
  echo "$fn $?"
done
```

Direct run exited 66 in 198.48 s, 66 passed and only clipboard copy failed.
It crossed 90 s between copy stays (89.87) and copy fails (93.18), finished
dialog cancellation at 106.89 and reached cleanup at 198.16. The parent
reported 1R+1F in the model and the child 1L. All 31 functions completed
individually in 139.30 s summed. cliClipboard returned 1 (child 66).
numberHighlightOnZoomedCroppedCanvas, editorKeyboardHelp,
editorSavesOnlyOnRequest and annotationBoxAtTwoHundredPercent returned 66
with 1L each after passing assertions. The other 26 returned 0. Slow examples
include editorOutputLifecycle (18.20), windowCaptureInterrupted (15.81),
editorFontDialogDraftsAndRestoresFocus (11.36) and editorCloseConfirmation
(10.32). shutdownDuringProbe took 0.14 s.

Five main-thread snapshots show SVG decoding, connection cleanup, palette
evaluation and two synchronous QML loader waits. In full run 2 the waiting
GUI thread was in internalCallMethodInThread while QQmlThread was building
metaobjects in appendSignal under TSan atomic tracking. These are real
temporary waits. Continued row progress, aggregate cost and direct completion
support **instrumentation limitation** for the session deadline. No persistent
wait cycle was observed. The first launcher timeout at 15.04 s remains
**unresolved** after pickerKeyboard(16777221-empty). Its attachment failed.
Repeat under concurrent load with the ancestor watcher at 12 s for attribution.
The historical region stalls lack contemporaneous stacks too. Capture those
before 10/15 s if they recur. Commit 9b71cca already holds the layout query
through duplicate input, covering the prior shift-keypad timing failure.

#### Classification against the original stacks

- **Instrumentation limitation** for clockjoin leaks, registry aborts and
  watchdog teardown. See the paired pthread controls and binding trace above.
  QtTest qtestcase.cpp:1217–1241 signals ThreadEnd and waits before condition
  destruction. Pool condition teardown also waits before deleting a running
  worker (qthreadpool.cpp:294–308). The original runtime missed that join.
- **Instrumentation limitation** for discovery publication, GLib wakeup,
  pool queue, storage and runnable handoff, binding list initialization,
  posted event relocation, queued slot/event disposal and manager teardown.
  The source paths above identify the ordering edges. QBasicMutex in
  qmutex.h uses acquire/release compare-exchange on its fast path.
  `nm -D` shows __tsan_atomic64_compare_exchange_val in local QtCore
  and no such hook in system QtCore. A pthread interceptor cannot see
  that inline path. The manager moves itself before start and waits after
  quit (qdbusconnectionmanager.cpp:105–118,143–160). Discovery deletes the
  worker on finished and targets the owner's event queue.
- **Instrumentation limitation** for the original PNG QString access.
  On the replacement-runtime build with system Qt, run offscreen under
  `gdb -nx --args build/runtime-check/app/tests/png-output-test failedWriteAndDialogCancellationPreserveDestination`.
  Break on `__tsan_on_report`, run, take `bt 35`, then continue (exit 66).
  The missing memcpy caller is QString::append via QDirListing::begin,
  QFileInfoGatherer::getFileInfos and run. Lines 153–164, 333–348 and
  434 connect the locked enqueue to a retained local path and listing.
  **Dependency defect** for the separate Qt vector race. Both full PNG
  runs and the standalone model match maybeSignalConnected against
  resizeSignalVector and deleteOrphaned. Session also reaches this path.
- **Instrumentation limitation** for row transforms and completed painter
  jobs versus main-thread blends or copies. RegionSelection::confirm copies
  the crop before rendering (region_selection.cpp:189). RegionOverlay draws
  the source then annotations and shade in order (region_overlay.cpp:80–110).
  The latch above orders those calls. Of 158 isolated-runtime reports
  containing BlendSrcGeneric, 157 pair a worker with main. **Unresolved**
  for T42 versus T44 at qdrawhelper.cpp:4259. Disjoint span indices do
  not prove disjoint destination bytes. The old trace lacks job identifiers.
  Trace raster buffer, job, y and x ranges per segment on recurrence to
  distinguish overlap from successive jobs.
- **Instrumentation limitation** for connection mutex initialization and
  identified pending reply publication. BlockingQueuedConnection returns
  the initialized connection through QLatch (qdbusconnectionmanager.cpp:167,
  qmetaobject.cpp:1755, qobject.cpp:492). The pending reply uses the call
  mutex described above. **Dependency defect** for the private libdbus
  lock cycle reproduced independently above, with no demonstrated deadlock.
- **Unresolved** for unattributed message string, QVariant and byte-array
  accesses including _dbus_string_init_const and replaceArgEscapes, and
  condition destruction versus wakeAll. The six symbolized session
  condition reports pair main with QDBusConnection T64 during copy/save
  notifications. The old frames stop at QWaitCondition. Neither those
  frames nor the child allocation stacks identify a particular call or
  event. Trace the child at __tsan_on_report with matching system Qt
  debug information and correlate message storage and condition addresses
  with processFinishedCall before extending the mutex argument to them.

Existing probes suffice for both dependency reports. No issues submitted,
production edits, suppressions, assertion changes or timeout changes.
`git diff --check` passed.
