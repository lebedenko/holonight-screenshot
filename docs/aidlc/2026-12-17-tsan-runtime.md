# Validate ThreadSanitizer join tracking

Status: Verified

## Inception

Follow the [investigation](2026-12-17-tsan-investigation.md) with an isolated
development runtime check before background editor exports.

### Acceptance criteria

- [x] Both probes avoid false leaks and registry assertions or document the upstream blocker.
- [x] Classify remaining suite findings separately from join tracking.
- [x] Pass all 11 ordinary tests with no production changes, suppressions or relaxed checks.

## Construction

- [x] Preserve standalone pthread and QThread controls.
- [x] Check upstream and installed runtimes and validate an isolated candidate.
- [x] Compare the suite with the previous runs.

## Verification and handoff

### Runtime selection

On Arch x86-64, glibc 2.44 and Qt 6.12.1, Clang/compiler-rt 23.1.7 and
GCC/libtsan 16.2.1 both passed two plain joins. Both exited 66 on the
[clockjoin probe](../../tests/tsan/pthread_join.c) after the first successful
join, asserting at sanitizer_thread_registry.cpp:186 on the next create.
The [Qt probe](../../tests/tsan/qthread_wait.cpp) returned true from wait
on both, then exited 66 with a finished thread leak and a binding allocation
versus QThreadData destruction report.

[LLVM PR 240051](https://github.com/llvm/llvm-project/pull/240051) adds the
missing Linux interceptor. With Clang 23.1.7 and compiler-rt built at that
commit, both join modes returned zero twice and QThread wait returned true.
All three processes exited zero without diagnostics. The candidate includes
other upstream changes since 23.1.7, so suite differences alone cannot
attribute every disappeared warning to this patch.

### Reproduction

Use a fresh ignored directory from the component root. The standalone probes
stay outside CTest. To check an installed runtime, omit the resource directory
from the probe commands and use the corresponding C and C++ drivers.

```sh
d=$PWD/build/runtime-check
rev=60cd43d2cecff2b9ca9bf6c45bccadb878f545d7
mkdir -p "$d"
curl -fsSL "https://codeload.github.com/llvm/llvm-project/tar.gz/$rev" |
  tar -xz -C "$d" --strip-components=1 "llvm-project-$rev/compiler-rt" \
    "llvm-project-$rev/cmake" "llvm-project-$rev/llvm/cmake"
target=$(clang -dumpmachine)
CC=clang CXX=clang++ cmake -S "$d/compiler-rt" -B "$d/rt" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON \
  -DCMAKE_C_COMPILER_TARGET="$target" -DCMAKE_CXX_COMPILER_TARGET="$target" \
  -DCOMPILER_RT_SANITIZERS_TO_BUILD=tsan -DCOMPILER_RT_BUILD_BUILTINS=OFF \
  -DCOMPILER_RT_BUILD_XRAY=OFF -DCOMPILER_RT_BUILD_LIBFUZZER=OFF \
  -DCOMPILER_RT_BUILD_PROFILE=OFF -DCOMPILER_RT_BUILD_MEMPROF=OFF \
  -DCOMPILER_RT_BUILD_ORC=OFF
ninja -C "$d/rt" clang_rt.tsan-x86_64 clang_rt.tsan_cxx-x86_64
ninja -C "$d/rt" lib/tsan/rtl/clang_rt.tsan-x86_64.syms-stamp \
  lib/tsan/rtl/clang_rt.tsan_cxx-x86_64.syms-stamp

# Match Arch Clang's per-target resource layout, including the export lists.
mkdir -p "$d/resource/lib/$target"
ln -s "$(clang -print-resource-dir)/include" "$d/resource/include"
for f in "$d"/rt/lib/linux/*.a*; do
  name=$(basename "$f" | sed 's/-x86_64//')
  ln -s "$f" "$d/resource/lib/$target/$name"
done
clang -resource-dir="$d/resource" -g -fsanitize=thread -pthread tests/tsan/pthread_join.c -o "$d/join"
clang++ -resource-dir="$d/resource" -g -fsanitize=thread tests/tsan/qthread_wait.cpp $(pkg-config --cflags --libs Qt6Core) -o "$d/wait"
"$d/join" --plain && "$d/join" && "$d/wait" && nm -D "$d/wait" | grep clockjoin
CC=clang CXX=clang++ cmake --preset tsan -B "$d/app" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread -resource-dir=$d/resource" &&
cmake --build "$d/app" -j12
python3 scripts/run-tsan.py --test-dir "$d/app"
```

Checked the dynamic symbol table with `nm -D` for the application and all
test executables. Each exposed pthread_clockjoin_np. No host installation,
preset, timeout, exit policy or suppression changes. `task test` passed
11/11 in 66.67 s. Both suites ran outside the sandbox for local sockets.

### Suite comparison

The isolated run returned 8 with 19 process logs. Capture, CLI, grim and
editor passed. All 11 failed in the previous run B. Neither region test
timed out. The previous 14 leaks and four registry assertions dropped to
zero, and the QtTest watchdog shutdown reports did not recur. The new run
recorded 407 data races and six lock-order inversions versus 71 and four
in B. Session reached all 67 rows and overlay all 12. The larger counts
include repeated stacks and newly reached paths, so they cannot measure
a change in defect rate. Counts below exclude focused repeats.

| Process group | Races | Inversions | Evidence and classification |
| --- | ---: | ---: | --- |
| region | 5 | 0 | Qt image transform runnable, queue and pool storage, as in B |
| png-output | 1 | 0 | QFileInfoGather string copy versus QString construction during dialog cancellation remains unresolved |
| session | 285 | 1 | Discovery handoff, GLib wakeup, Qt binding, painting and DBus groups detailed below |
| Screenshot children of session | 13 | 1 | Four binding list pairs plus QtDBus delivery, wait condition teardown and libdbus initialization |
| launcher and region-preview | 20 | 0 | 16 and four Qt binding list reports respectively |
| region-overlay | 54 | 0 | Four binding reports and 50 Qt pool queue, array and software painting job reports |
| color-picker and its children | 29 | 4 | QtDBus slot and posted event disposal, queue relocation, message strings and libdbus connection locking |

For unsymbolized child frames, checked library offsets with
`llvm-symbolizer --obj=/usr/lib/libQt6Core.so.6 0x2b9dae 0x1ed664`
(binding list disposal versus moveToThread) and libdbus-1.so.3 offsets
0x15ee3 and 0x17074 (connection setup versus disconnect). System libraries
lack matching instrumentation. Library stacks identify where to investigate
and cannot establish that synchronization is correct.

- **Discovery publication remains unresolved.** Two session reports read
  the captured pointer and five-byte result in the
  [queued lambda](../../src/capture/capture_session.cpp#L515) against
  construction of its callable on the worker. Callable and event disposal
  also conflict with allocation. The result is copied by value and the
  owner assigns helpers. The reports concern delivery before the final join.
  Trace enqueue and dequeue with instrumented QtCore. Separately,
  shutdownDuringProbe shows GLib g_wakeup_signal writing an eventfd versus
  g_wakeup_new creating it. Check dispatcher initialization during shutdown.
- **Qt work queues and painting.** Session includes 42 binding list reports,
  99 QThreadPoolThread::run reports and 76 runnable helper deletions.
  These match earlier library patterns. Treat BlendSrcGeneric writes versus
  other blends or QImage::copy as unresolved pixel access until instrumented
  QtGui can show whether pool completion orders the copies.
- **DBus and teardown.** Session also reaches pending-call, QVariant list,
  string, queued connection and event destruction versus creation. Check
  ownership and QWaitCondition destruction versus wakeAll separately with
  instrumented Qt. All six potential deadlocks involve libdbus connection
  setup and shared disconnect. Retain the independent lock-order follow-up.
  Child exit 66 failed session clipboard copy and picker success, early
  response and cancellation comparisons.

### Independent overlay failure

[selectionActions(shift-keypad-enter)](../../tests/region_overlay_test.cpp#L153)
observed one selection where zero was expected immediately after keyClick.
Running just `region-overlay-test selectionActions:shift-keypad-enter` with
the CTest offscreen, empty platform theme, Basic style and software backend
reproduced line 153 in 3/3 isolated TSan runs (exit 66) and passed 3/3 dev
runs. Investigate when [layout verification](../../src/capture/region_overlay.cpp#L556)
completes during key delivery. This timing-sensitive assertion is independent
of the registry abort. Its cause remains open.

The isolated runtime is suitable for further join diagnostics. The installed
runtimes still lack the interceptor. Keep the above checks separate from
background export lifecycle tests and retain the existing failure criteria.
