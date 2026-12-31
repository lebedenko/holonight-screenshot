"""Build the M13 editor probe in an isolated copy, then run it inside private Sway."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
import time

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PROBE = Path("editor-probe")
APP = PROBE / "out/apps/screenshot/holonight-screenshot"

# Inject only in the isolated build. The same binary runs both settings.
INCLUDES = """
#include <QElapsedTimer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <QTimer>
"""

INPUT = """
  auto* win = qobject_cast<QQuickWindow*>(window);
  auto frame = std::make_shared<QElapsedTimer>();
  auto elapsed = std::make_shared<QElapsedTimer>();
  connect(win, &QQuickWindow::afterFrameEnd, this, [frame] {
    if (frame->isValid()) {
      qInfo() << "zoom" << frame->nsecsElapsed();
      frame->invalidate();
    }
  });
  connect(this, &Workflow::exportingChanged, this, [this, elapsed] {
    if (!exporting()) {
      qInfo() << "complete" << elapsed->nsecsElapsed();
    }
  });
  QTimer::singleShot(190, this, [this, win, frame, elapsed] {
    auto* viewport = win->findChild<QQuickItem*>("editor-viewport");
    auto center = viewport->mapToScene(viewport->boundingRect().center()).toPoint();
    document_.setTool(EditorDocument::Rectangle);
    auto later = [this](int ms, auto fn) { QTimer::singleShot(ms, this, fn); };
    later(60, [win] { QTest::keyClick(win, Qt::Key_Plus, Qt::ControlModifier); });
    later(150, [win, center] {
      QTest::mousePress(win, Qt::MiddleButton, {}, center);
      QTest::mouseMove(win, center - QPoint(20, 20));
      QTest::mouseRelease(win, Qt::MiddleButton, {}, center - QPoint(20, 20));
    });
    later(230, [this] { document_.begin({1720, 800}, 2); });
    for (int i = 1; i <= 5; ++i) {
      later(240 + i * 60, [this, i] { document_.move({1720. + 20 * i, 800. + 10 * i}); });
    }
    later(610, [this] {
      document_.finish({1820, 850});
      document_.setTool(EditorDocument::Select);
      document_.begin({1720, 800}, 3);
    });
    later(710, [this] { document_.move({1740, 820}); });
    later(810, [this] {
      document_.finish({1740, 820});
      document_.beginAnnotationResize({1840, 870}, Qt::RightEdge | Qt::BottomEdge);
    });
    later(910, [this] { document_.move({1880, 890}); });
    later(1010, [this] { document_.finish({1880, 890}); });
    later(1100, [this] { document_.setPropertyValue("width", 9); });
    later(1200, [win] {
      QMetaObject::invokeMethod(win->findChild<QObject*>("editor-swatch-color"), "clicked");
    });
    later(1360, [win] {
      auto* popup = win->findChild<QObject*>("editor-color-dialog");
      qInfo() << "popover" << popup->property("visible").toBool();
      QMetaObject::invokeMethod(popup, "close");
    });
    later(1500, [this] {
      for (int i = 0; i < 40; ++i) {
        document_.setPropertyValue("width", 5 + i % 10);
      }
    });
    later(1700, [viewport] { viewport->parentItem()->forceActiveFocus(); });
    later(1750, [this, win, frame, elapsed] {
      elapsed->start();
      QTest::keyClick(win, options_.path.isEmpty() ? Qt::Key_C : Qt::Key_S, Qt::ControlModifier);
      qInfo() << "shortcut" << elapsed->nsecsElapsed();
      if (!exporting()) {
        qFatal("Export shortcut did not dispatch");
      }
      QTimer::singleShot(60, this, [this, win, frame] {
        qInfo() << "active" << exporting();
        frame->start();
        QTest::keyClick(win, Qt::Key_Plus, Qt::ControlModifier);
      });
    });
  });
"""


def build():
    PROBE.mkdir()
    for directory in ("apps", "src", "protocols", "cmake"):
        shutil.copytree(ROOT / directory, PROBE / directory)
    shutil.copy(ROOT / "CMakeLists.txt", PROBE)
    app = PROBE / "apps/screenshot"
    with (app / "CMakeLists.txt").open("a") as cmake:
        cmake.write("\nfind_package(Qt6 REQUIRED COMPONENTS Test)\n"
                    "target_link_libraries(holonight-screenshot PRIVATE Qt6::Test)\n")
    workflow = app / "workflow.cpp"
    source = workflow.read_text()
    marker = "  window->setVisible(true);"
    assert source.count(marker) == 1
    workflow.write_text(INCLUDES + source.replace(marker, INPUT + marker))
    encoder = PROBE / "src/capture/png_encoder_p.h"
    marker = "  if (compression >= 0)"
    source = encoder.read_text()
    assert source.count(marker) == 1
    encoder.write_text(source.replace(marker, '  compression = qEnvironmentVariableIntValue("M17_LEVEL");\n' + marker))
    subprocess.run(["cmake", "-S", PROBE, "-B", PROBE / "out", "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo"], check=True)
    subprocess.run(["cmake", "--build", PROBE / "out", "-j", "4", "--target", "holonight-screenshot"], check=True)


def paste():
    return subprocess.check_output(["wl-paste", "--type", "image/png"], timeout=10)


def run(layout, operation, level, trial):
    name = f"{layout}-{operation}-{level}-{trial}"
    output = Path(name + ".png")
    env = dict(os.environ, M17_LEVEL=str(level), XDG_STATE_HOME=str(Path.cwd() / name))
    args = [APP, "--target", "screen", "--delay-ms", "0"]
    if operation.startswith("editor"):
        args.append("--editor")
    if operation.endswith("save"):
        args.extend(["--output", output.resolve()])
    with open(name + ".log", "w") as log:
        subprocess.run(args, env=env, stderr=log, check=True, timeout=45)
    if operation.endswith("copy"):
        output.write_bytes(paste())
        if trial == 0:
            time.sleep(5)
            assert paste() == output.read_bytes()
    with Image.open(output) as image:
        assert image.size == (3840 * layout, 2160)
        pixels = hashlib.sha256(image.convert("RGBA").tobytes()).hexdigest()
    print(name, pixels, flush=True)
    if operation.startswith("direct"):
        return pixels, None
    log = Path(name + ".log").read_text().splitlines()
    assert "popover true" in log and "active true" in log, name
    values = [float(next(line.split()[1] for line in log if line.startswith(key + " "))) / 1e6
              for key in ("shortcut", "complete", "zoom")]
    return pixels, values


def compare(layout, operation, level):
    results = {-1: [], level: []}
    reference = None
    count = 12 if operation.startswith("editor") else 1
    for trial in range(count):
        for setting in ([-1, level] if trial % 2 == 0 else [level, -1]):
            pixels, values = run(layout, operation, setting, trial)
            if reference is None:
                reference = pixels
            assert pixels == reference, name
            if trial >= 2:
                results[setting].append(values)
            time.sleep(.5)
    if count > 1:
        base, candidate = [list(map(median, zip(*rows))) for rows in results.values()]
        print("MEDIANS", layout, operation, level, base, candidate, flush=True)
        for i in (0, 2):
            assert candidate[i] <= base[i] + max(2, base[i] * .1), operation


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", action="store_true")
    parser.add_argument("--copy", type=int, choices=range(101))
    parser.add_argument("--save", type=int, choices=range(101))
    args = parser.parse_args()
    if args.build:
        build()
        return
    if args.copy is None or args.save is None:
        parser.error("Provide a comparison setting for each destination")
    layout = int(os.environ["WLR_HEADLESS_OUTPUTS"])
    with subprocess.Popen(["out/tests/png-benchmark", "desktop", "noise.png"]) as desktop:
        try:
            time.sleep(1)
            # Tiled texture windows fill each output without obscuring the floating editor.
            subprocess.run(["swaymsg", "[title=^HEADLESS-]", "fullscreen disable"], check=True)
            time.sleep(1)
            for path, level in (("copy", args.copy), ("save", args.save)):
                for operation in ("direct", "editor"):
                    compare(layout, operation + "-" + path, level)
        finally:
            desktop.terminate()


if __name__ == "__main__":
    main()
