"""M18 desktop acquisition measurements. Run from build/m18, inside private Sway for captures."""
import argparse
from collections import Counter
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
SOURCE = Path("probe")
APP = Path("out/apps/screenshot/holonight-screenshot")
LAYOUTS = {
    "single": (1, 3840, 1),
    "split": (2, 3840, 1),
    "wide": (2, 7680, 1),
    "mixed": (2, 7680, 2),
}


def instrument(relative, changes):
    file = SOURCE / relative
    source = file.read_text()
    for marker, replacement in changes:
        if source.count(marker) != 1:
            raise ValueError(f"Expected one match in {file}: {marker}")
        source = source.replace(marker, replacement)
    file.write_text('#include "desktop_profile.h"\n' + source)


def build():
    SOURCE.mkdir()
    for name in ("apps", "src", "protocols", "cmake", "tests"):
        shutil.copytree(ROOT / name, SOURCE / name)
    shutil.copy(ROOT / "CMakeLists.txt", SOURCE)
    shutil.copy(ROOT / "tests/fixtures/desktop_profile.h", SOURCE / "src/capture")
    instrument("apps/screenshot/workflow.cpp", [
        ("  session_.discover();", '  profile::mark("discover");\n  session_.discover();'),
        ("    ready_ = true;", '    profile::mark("discovered");\n    ready_ = true;'),
        ("void Workflow::captured(const CaptureFrame& frame) {",
         'void Workflow::captured(const CaptureFrame& frame) {\n  profile::mark("delivered");'),
        ("  const auto error = options_.path.isEmpty() ? copyPng(image) : savePng(options_.path, image);",
         '''  profile::mark("result");
  profile::result(image);
  QCoreApplication::exit(0);
  return;
  const auto error = options_.path.isEmpty() ? copyPng(image) : savePng(options_.path, image);'''),
    ])
    instrument("src/capture/capture_session.cpp", [
        ("    cachePath_ = helperCachePath(displayFd_);",
         '    profile::mark("helpers");\n    cachePath_ = helperCachePath(displayFd_);'),
        ("      } else if (loadCache()) {",
         '      } else if (loadCache()) {\n        profile::mark("cached");'),
        ("      done_(helpers_);", '      profile::mark("helpersDone");\n      done_(helpers_);'),
    ])
    instrument("src/capture/grim_acquisition.cpp", [
        ("  connect(&process_, &QProcess::finished, this, &GrimAcquisition::finished);",
         '''  connect(&process_, &QProcess::started, this, [this] {
    if (stage_ == Stage::Capture) profile::mark("started");
  });
  connect(&process_, &QProcess::readyReadStandardOutput, this, [this] {
    if (stage_ == Stage::Capture) {
      if (!profile::last.wall) profile::mark("first", process_.bytesAvailable());
      profile::last = profile::sample();
    }
  });
  connect(&process_, &QProcess::finished, this, &GrimAcquisition::finished);'''),
        ("  cursor_ = cursor;", '  profile::mark("acquire");\n  cursor_ = cursor;'),
        ("  timeout_.start(timeoutMs);",
         '''  profile::mark(stage_ == Stage::Before ? "before" : stage_ == Stage::After ? "after" :
                stage_ == Stage::Verifying ? "verify" : "grim");
  timeout_.start(timeoutMs);'''),
        ("  auto data = process_.readAllStandardOutput();",
         '''  if (stage_ == Stage::Capture) profile::report("last", profile::last);
  profile::mark(stage_ == Stage::Before ? "beforeExit" : stage_ == Stage::After ? "afterExit" :
                stage_ == Stage::Verifying ? "verifyExit" : "grimExit");
  auto data = process_.readAllStandardOutput();'''),
        ("    png_ = std::move(data);", '    profile::mark("buffered", data.size());\n    png_ = std::move(data);'),
        ("  auto layout = parseLayout(data, wlr_);",
         '''  profile::mark(stage_ == Stage::Before ? "parseBefore" : stage_ == Stage::After ?
                "parseAfter" : "parseVerify");
  auto layout = parseLayout(data, wlr_);'''),
        ("    layout_ = std::move(layout->identity);",
         '    profile::mark("parsedBefore");\n    layout_ = std::move(layout->identity);'),
        ("  if (stage_ == Stage::Verifying) {\n    stage_ = Stage::Done;",
         '''  profile::mark(stage_ == Stage::Verifying ? "parsedVerify" : "parsedAfter");
  if (stage_ == Stage::Verifying) {
    stage_ = Stage::Done;'''),
        ('    arguments.append(QStringLiteral("-"));',
         '''    const auto mode = qgetenv("M18_MODE");
    if (mode == "ppm") arguments = {QStringLiteral("-s"), arguments[1], QStringLiteral("-t"), QStringLiteral("ppm")};
    else arguments[5] = mode == "zero" ? QStringLiteral("0") : QStringLiteral("1");
    arguments.append(QStringLiteral("-"));'''),
        ('  const auto image = QImage::fromData(png_, "PNG");',
         '''  profile::mark("decode");
  const auto image = QImage::fromData(png_, qgetenv("M18_MODE") == "ppm" ? "PPM" : "PNG");
  profile::mark("decoded");'''),
        ("  emit captured(CaptureFrame(image, std::move(mapping_)));",
         '''  profile::mark("freeze");
  const CaptureFrame frame(image, std::move(mapping_));
  profile::mark("frozen");
  emit captured(frame);'''),
    ])
    instrument("src/capture/region_overlay.cpp", [
        ("    ready_ = true;",
         '''    ready_ = true;
    profile::mark("ready");
    QTimer::singleShot(160, this, [this] {
      const int x = qEnvironmentVariableIntValue("M18_X");
      selection_.begin({qreal(x), 180}, *frame_, true);
      selection_.move({qreal(x + 500), 480});
      selection_.release({qreal(x + 500), 480});
      profile::mark("confirm");
      confirm(primarySelectionAction());
    });'''),
        ("      auto crop = desktop_ ? frame_->image() : selection_.confirm(*frame_);",
         '''      profile::mark("crop");
      auto crop = desktop_ ? frame_->image() : selection_.confirm(*frame_);
      profile::mark("cropped");'''),
    ])
    # Use opposite halves of the same fixture on the matched 4K split layout.
    instrument("tests/png_benchmark.cpp", [
        ("      auto image = texture.copy(QRect(QPoint(), screen->size() * screen->devicePixelRatio()));",
         '''      const auto size = screen->size() * screen->devicePixelRatio();
      const int x = screen->name() == "HEADLESS-2" && texture.width() > size.width() ? size.width() : 0;
      auto image = texture.copy(QRect(QPoint(x, 0), size));'''),
    ])
    subprocess.run(["cmake", "-S", SOURCE, "-B", "out", "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo", "-DBUILD_TESTING=ON"], check=True)
    subprocess.run(["cmake", "--build", "out", "-j", "4", "--target",
                    "holonight-screenshot", "png-benchmark"], check=True)


def configure(layout):
    if layout in ("split", "wide"):
        width = LAYOUTS[layout][1] // 2
        for index in [1, 2]:
            subprocess.run(["swaymsg", "output", f"HEADLESS-{index}", "mode", f"{width}x2160",
                            "pos", str((index - 1) * width), "0", "scale", "1"], check=True)
        time.sleep(1)
    subprocess.run(["wlr-randr"], check=True)


def reference(path, scale, x=None):
    args = ["grim", "-s", str(scale), "-t", "png", "-l", "1"]
    if x is not None:
        args.extend(["-g", f"{x},180 500x300"])
    subprocess.run([*args, path], check=True)
    # Isolate reference decoding so its peak RSS is not inherited by a capture.
    result = subprocess.check_output([sys.executable, "-c", """
import hashlib, sys
from PIL import Image
with Image.open(sys.argv[1]) as image:
    print(*image.size, hashlib.sha256(image.convert("RGBA").tobytes()).hexdigest())
""", path], text=True)
    width, height, digest = result.split()
    return (int(width), int(height)), digest


def cpu_ticks():
    with open("/proc/stat") as stat:
        ticks = list(map(int, stat.readline().split()[1:9]))
    return sum(ticks), ticks[3]


def cpu_profile(folder, scale):
    # The Linux gperftools profile stores native words followed by the process maps.
    path = folder / "grim.prof"
    env = dict(os.environ, LD_PRELOAD="libprofiler.so", CPUPROFILE=str(path.resolve()),
               CPUPROFILE_FREQUENCY="499")
    subprocess.run(["grim", "-s", str(scale), "-t", "png", "-l", "1", os.devnull],
                   env=env, check=True)
    data = path.read_bytes()
    word = struct.Struct("@L")
    offset = 0

    def read_word():
        nonlocal offset
        value, = word.unpack_from(data, offset)
        offset += word.size
        return value

    if [read_word() for _ in range(3)] != [0, 3, 0]:
        raise ValueError("Unexpected gperftools header")
    period = read_word()
    read_word()
    leaves = Counter()
    while True:
        count, depth = read_word(), read_word()
        stack = [read_word() for _ in range(depth)]
        if count == 0:
            break
        leaves[stack[0]] += count
    maps = []
    for line in data[offset:].decode().splitlines():
        fields = line.split()
        if len(fields) >= 6 and "x" in fields[1]:
            start, end = map(lambda addr: int(addr, 16), fields[0].split("-"))
            maps.append((start, end, Path(fields[5]).name))
    modules = Counter()
    for pc, count in leaves.items():
        name = next((name for start, end, name in maps if start <= pc < end), "unknown")
        modules[name] += count
    if not modules:
        raise ValueError("Empty CPU profile")
    print(folder, "period_us", period, "samples", sum(modules.values()), modules, flush=True)


def capture(folder, target, mode, trial, x, expected, cold=False):
    name = f"{target}-{mode}-{trial}"
    env = dict(os.environ, M18_MODE=mode, M18_X=str(x), XDG_STATE_HOME=str(folder / name))
    args = [APP, "--target", target, "--delay-ms", "0", "--output", folder / "result.png"]
    while True:
        time.sleep(.5)
        total, idle = cpu_ticks()
        start = time.monotonic_ns() // 1000
        if cold:
            # Use a fresh helper cache key even if the previous attempt was contended.
            env["PATH"] = str(folder / name / str(start)) + os.pathsep + os.environ["PATH"]
        result = subprocess.run(args, env=env, stderr=subprocess.PIPE, text=True, timeout=30)
        end, unused = cpu_ticks()
        fraction = (unused - idle) / (end - total)
        log = folder / (name + ".log")
        log.write_text(f"spawn {start}\nidle {fraction}\n" + result.stderr)
        result.check_returncode()
        lines = result.stderr.splitlines()
        if trial >= 0 and ("m18 cached " in result.stderr) == cold:
            raise ValueError(f"{log}: unexpected helper cache state")
        pixels = next(line.split() for line in lines if line.startswith("pixels "))
        actual = (tuple(map(int, pixels[1:3])), pixels[3])
        if actual != expected and mode == "ppm":
            print("Rejected PPM", log, actual, expected, flush=True)
        elif actual != expected:
            raise ValueError(f"{log}: decoded pixels differ from reference: {actual} vs {expected}")
        if fraction >= .8:
            print(folder, name, x, round(fraction, 3), time.strftime("%T"), flush=True)
            return
        print("Contended", log, round(fraction, 3), flush=True)
        log.rename(folder / (name + f"-retry-{start}.log"))
        time.sleep(5)


def profile(layout, fixture, run):
    outputs, width, scale = LAYOUTS[layout]
    folder = Path(run, layout, fixture)
    folder.mkdir(parents=True)
    configure(layout)
    with subprocess.Popen(["out/tests/png-benchmark", "desktop", fixture + ".png"]) as desktop:
        try:
            time.sleep(1)
            subprocess.run(["swaymsg", "[title=^HEADLESS-]", "fullscreen disable"], check=True)
            time.sleep(1)
            screen = reference(folder / "screen.png", scale)
            if screen[0] != (width, 2160):
                raise ValueError(f"Unexpected canvas {screen[0]}")
            if run == "cpu":
                cpu_profile(folder, scale)
                return
            regions = {x: reference(folder / f"area-{x}.png", scale, x) for x in (240, 1700)}
            modes = {"matrix": ["png"], "variants": ["png", "zero", "ppm"],
                     "repeat": ["zero", "png"], "pilot": ["png", "zero", "ppm"]}[run]
            if run == "matrix" and fixture == "ui":
                for trial in range(-2, 10):
                    capture(folder, "screen", "cold", trial, 0, screen, cold=True)
            jobs = [(target, mode) for mode in modes for target in ("screen", "area")]
            for trial in range(-2, -1 if run == "pilot" else 10):
                offset = (trial + 2) % len(jobs)
                for target, mode in jobs[offset:] + jobs[:offset]:
                    x = 1700 if outputs > 1 and trial % 2 else 240
                    expected = screen if target == "screen" else regions[x]
                    capture(folder, target, mode, trial, x, expected)
        finally:
            desktop.terminate()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("run", choices=["build", "pilot", "matrix", "cpu", "variants", "repeat"])
    parser.add_argument("layout", choices=LAYOUTS, nargs="?")
    parser.add_argument("fixture", choices=["ui", "noise", "independent"], nargs="?")
    args = parser.parse_args()
    if args.run == "build":
        build()
    elif args.fixture == "independent" and args.layout != "wide":
        parser.error("The independent noise control requires the wide layout")
    elif args.layout and args.fixture:
        profile(args.layout, args.fixture, args.run)
    else:
        parser.error("Select a layout and fixture")
