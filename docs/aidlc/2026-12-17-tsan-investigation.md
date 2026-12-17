# Investigate ThreadSanitizer findings

Status: Verified

## Inception

Establish a concurrency baseline before background editor exports. Follow up on the
[initial sanitizer run](2026-12-17-thread-sanitizer.md) within Screenshot.
Preserve UI, CLI, public APIs, release configuration and sanitizer failure conditions.

### Acceptance criteria

- [x] Classify each distinct finding with evidence.
- [x] Explain both region timeouts or identify blockers.
- [x] Track confirmed defects separately without suppressions.
- [x] Pass all 11 ordinary tests.

## Construction

- [x] Reproduce the CLI warning and trace CaptureSession lifetime.
- [x] Group full-suite reports and isolate timeout causes.

## Verification and handoff

### CaptureSession and the CLI warning

`task test:tsan -- -R '^cli$'` reproduced a finished QThread reported as leaked.
The [CLI test](../../tests/cli.cmake) stopped at `--list-targets` with child
status 66 and CTest status 8. Both full runs also saw this warning in the
session test's CLI child. The latter's executable offset `0x186e96` resolves
with `addr2line -Cf` to the other discovery branch (line 557 vs 539).

[run](../../apps/screenshot/main.cpp#L91) owns a stack
[Workflow](../../apps/screenshot/workflow.h#L155) with a session member.
Returning from the event loop unwinds that object before the application.
[CaptureSession](../../src/capture/capture_session.cpp#L876) owns State by
unique pointer. Its [discovery guard](../../src/capture/capture_session.cpp#L512)
allows one start. HelperDiscovery runs on State's QThread, checks interruption,
queues a value copy of the result to the owner and quits. Only the owner
callback changes the published capabilities. The finished signal schedules
worker deletion. [State destruction](../../src/capture/capture_session.cpp#L355)
requests interruption, quits and waits before releasing Wayland resources.
Interruption alone would not protect the captured State pointer. The wait
covers the producer and the owner context ties queued delivery to QObject
lifetime. No missing join or concurrent capability write was demonstrated.

### Independent join controls

On x86-64 Linux with Clang 23.1.7 and Qt 6.12.1, temporary probes built with
`clang++ -fsanitize=thread` established a third-party runtime limitation.

- An empty QThread subclass overriding `run()`, started and waited on from
  main (linked with `pkg-config --cflags --libs Qt6Core`), returned true from
  wait. TSan still reported a finished thread leak and a Qt binding allocation
  versus QThreadData teardown race.
- `LD_DEBUG=bindings` on the instrumented CLI showed QtCore binding
  `pthread_clockjoin_np` directly to libc. `nm -D` on the probe showed
  interceptors for join, tryjoin and timedjoin but none for clockjoin.
- With Qt removed, loop twice creating a no-op pthread and joining it with
  `pthread_clockjoin_np(t, nullptr, CLOCK_MONOTONIC, nullptr)`. The first join
  returned zero. The next create hit the same `live_.try_emplace` assertion
  at `sanitizer_thread_registry.cpp:186` as the suite. Using
  `pthread_join(t, nullptr)` instead completed both joins with zero and
  reused the same thread ID without warnings.

### Full-suite inventory

Compared the previous component run (A, saved task output for the
[original investigation](2026-12-17-thread-sanitizer.md)) with a fresh
`task test:tsan` (B, outside the sandbox for test sockets). Each produced
19 process logs and CTest status 8. Group by warning type, thread role and
conflicting operations or lock pair, ignoring addresses, PIDs and repeated
child launches. Counts exclude focused reruns. Registry failures are separate
from warnings. Third-party identifies the implicated library or runtime.
It does not establish that a library race is harmless. System Qt lacks
the component's instrumentation, so synchronization may be invisible.

| Finding and stack evidence | A | B | Classification |
| --- | ---: | ---: | --- |
| Finished QThread leaks from CLI discovery, both branches | 2 | 2 | Third-party join tracking, reproduced above |
| Finished QtTest Watchdog, QFileInfoGather, pooled and QDBusConnection threads via QThread::start | 10 | 12 | Third-party, same join path (B split 6/1/1/4) |
| Registry assertion on next QThread start in session discovery or QQmlThread startup in launcher, region-preview and (B only) region-overlay | 3 | 4 | Third-party runtime, pthread control above |
| QtTest logger shutdown memset vs watchdog condition wait or clockwait in capture, grim, png-output, editor, color-picker and (B only) region | 5 | 6 | Third-party QtTest teardown |
| Binding list storage deletion and setStatusAndClearList vs pre-start allocation and addObjectUnlessAlreadyStatus in launcher and both QML region tests | 6 | 6 | Third-party QQmlThread initialization |
| QFileInfoGather string copyAppend vs QString construction at [dialog cancellation](../../tests/png_output_test.cpp#L70) | 1 | 1 | Unresolved, stacks show the dialog boundary but omit the handoff |
| Pool queue page, runnable and callable deletion vs enqueueTask or creation for region color transform and overlay solid/generic blending | 1 | 14 | Third-party Qt image and software painter jobs (B split 3/11 by test) |
| Pool array allocation, reallocation and relocation in region and overlay | 1 | 5 | Third-party Qt pool storage |
| Region QWaitCondition mutex destruction vs pooled timed wait | 0 | 1 | Third-party Qt pool teardown |
| Picker test and children, slot disposal vs invokeMethodCallableHelper | 8 | 9 | Third-party QtDBus queued calls |
| Same processes, event deletion vs invokeMethodImpl | 8 | 9 | Third-party Qt event delivery |
| dbus_connection_get_is_connected mutex lock vs _dbus_platform_rmutex_new | 8 | 8 | Third-party libdbus connection initialization |
| Picker child QPostEvent array relocation vs relocation or reallocation | 4 | 4 | Third-party Qt posted event queue |
| Picker child QDBusMessagePrivate string destruction vs append | 3 | 2 | Unresolved message lifetime across threads |
| Picker child _dbus_string_init_const strlen and replaceArgEscapes copy vs Qt byte and character array allocations | 0 | 2 | Unresolved string publication, one each |
| QObjectPrivate destruction vs moveToThread allocation in picker test and children | 4 | 4 | Third-party QtDBus shutdown |
| Lock cycle between _dbus_connection_new_for_transport and _dbus_lock during shared connection disconnect | 4 | 4 | Third-party libdbus potential deadlock, both orders on connection thread |

Totals are 49/71 races, 12/14 leaks and 4/4 inversions (65/89 warnings).
All 11 entries failed in B. Child status 66 explains the CLI failure,
[session comparison](../../tests/session_test.cpp#L402) and
[picker comparisons](../../tests/color_picker_test.cpp#L156) for success,
early response and cancel. Preserve those assertions. The runtime aborts
prevent full coverage.

### Region timeout blockers

[CTest limits](../../tests/CMakeLists.txt) stayed at 10 and 15 seconds.
A had no blocked-thread snapshots. Neither timeout reproduced in B or in
three subsequent `task test:tsan -- -R '^region(-overlay)?$'` runs.

- [region](../../tests/region_test.cpp) stopped after init at 10.02 s in A,
  with a pool queue warning during the first image transform. B completed
  all 14 QtTest cases in 0.32 s including process overhead. Repeats took
  0.21–0.23 s. The warning alone cannot distinguish slow reporting from a
  stalled worker.
- [region-overlay](../../tests/region_overlay_test.cpp) stopped during
  selectionActions(return) at 15.03 s in A after QML binding and pool
  reports. B passed that row then hit the registry assertion in 0.89 s.
  Repeats hit it in 0.76–0.96 s. This blocks observation of later rows
  and does not explain the original timeout.

### Separate follow-ups

1. Validate a runtime that intercepts clockjoin with both controls before
   rerunning the suite. Capture all thread stacks before the existing CTest
   deadlines if either stall recurs, including the symbolizer's state.
2. Isolate dialog cancellation with instrumented Qt to trace path ownership.
3. Independently isolate picker message delivery and teardown with instrumented
   QtDBus and libdbus. Check string ownership and the lock cycle separately.

No confirmed Screenshot application or test defect warrants a code fix in
this investigation. Keep any fixes from these checks in separate reviews.
No suppressions, exit overrides, timeout changes or product edits were made.

`task test` outside the sandbox passed 11/11 in 62.69 s. Verification
covers the investigation criteria. The sanitizer suite remains red.
