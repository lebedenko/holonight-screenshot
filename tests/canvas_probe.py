"""Build and run the M21 editor investigation from build/m21."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
SOURCE = Path("source")
OUT = SOURCE / "out"
APP = OUT / "apps/screenshot/holonight-screenshot"
MODES = ("provider", "patch", "tiles")


def replace(path, old, new):
    content = path.read_text()
    if content.count(old) != 1:
        raise RuntimeError(f"Expected one occurrence of {old!r} in {path}")
    path.write_text(content.replace(old, new))


def build():
    SOURCE.mkdir()
    for directory in ("apps", "src", "protocols", "cmake", "tests"):
        shutil.copytree(ROOT / directory, SOURCE / directory)
    shutil.copy(ROOT / "CMakeLists.txt", SOURCE)
    # Tiled fixture windows leave the floating editor exposed.
    replace(SOURCE / "tests/png_benchmark.cpp", "window->showFullScreen();", "window->show();")
    app = SOURCE / "apps/screenshot"
    shutil.copy(ROOT / "tests/canvas_probe.h", app)
    with (app / "CMakeLists.txt").open("a") as cmake:
        cmake.write("\nfind_package(Qt6 REQUIRED COMPONENTS Test)\n"
                    "target_link_libraries(holonight-screenshot PRIVATE Qt6::Test)\n")
    replace(app / "editor_document.h", " private:", """ private:
  friend class CanvasProbe;""")
    workflow = app / "workflow.cpp"
    replace(workflow, '#include "workflow.h"', '#include "workflow.h"\n#include "canvas_probe.h"\n#include <QQmlContext>')
    replace(workflow, '  engine_->addImageProvider(QStringLiteral("capture")', """  qmlRegisterType<CanvasProbe>("CanvasInvestigation", 1, 0, "CanvasProbe");
  engine_->rootContext()->setContextProperty("incremental", CanvasProbe::incremental());
  engine_->addImageProvider(QStringLiteral("capture")""")
    replace(workflow, "    auto image = document_.render(true);", """    QElapsedTimer timer;
    timer.start();
    auto image = document_.render(true);
    CanvasProbe::provider(document_, timer.nsecsElapsed(), image);""")
    replace(workflow, "  window->setVisible(true);", """  QTimer::singleShot(200, this, [this, window] {
    CanvasProbe::run(qobject_cast<QQuickWindow*>(window), document_, this, options_.path);
  });
  window->setVisible(true);""")
    qml = app / "EditorCanvas.qml"
    replace(qml, "import QtQuick\n", "import QtQuick\nimport CanvasInvestigation 1.0\n")
    replace(qml, '            source: "image://capture/" + canvas.document.revision\n            cache: false',
            '''            source: incremental ? "" : "image://capture/" + canvas.document.revision
            cache: false

            CanvasProbe {
                id: probe
                objectName: "probe"
                visible: incremental
                width: canvas.document.view.width
                height: canvas.document.view.height
                textureSize: Qt.size(Math.ceil(width / Screen.devicePixelRatio),
                    Math.ceil(height / Screen.devicePixelRatio))
                scale: canvas.scaleFactor
                transformOrigin: Item.TopLeft
            }''')
    subprocess.run(["cmake", "-S", SOURCE, "-B", OUT, "-G", "Ninja",
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo", "-DBUILD_TESTING=ON"], check=True)
    compile_probe()


def compile_probe():
    shutil.copy(ROOT / "tests/canvas_probe.h", SOURCE / "apps/screenshot")
    subprocess.run(["cmake", "--build", OUT, "-j", "6", "--target",
                    "holonight-screenshot", "png-benchmark"], check=True)


def run(kind, only):
    import numpy as np
    from PIL import Image

    layout = int(os.environ["WLR_HEADLESS_OUTPUTS"])
    config = Path(os.environ["XDG_CONFIG_HOME"]) / "holonight-screenshot"
    config.mkdir(parents=True)
    (config / "config.toml").write_text("[general]\nclose_after_copy=false\nclose_after_save=false\n")
    noise = np.random.default_rng(17).integers(0, 256, (2160, 3840, 3), dtype=np.uint8)
    Image.fromarray(noise).save("noise.png")
    with subprocess.Popen([OUT / "tests/png-benchmark", "desktop", "noise.png"]) as desktop:
        try:
            time.sleep(1)
            for workload in ("empty", "layered"):
                for trial in range(12 if kind == "measure" else 1):
                    for offset in range(3):
                        mode = MODES[(trial + offset) % 3]
                        if only and mode != only:
                            continue
                        name = f"{kind}-{layout}-{workload}-{trial}-{mode}"
                        print(name, flush=True)
                        env = dict(os.environ, M21_MODE=mode, M21_CASE=workload, M21_RUN=kind,
                                   XDG_STATE_HOME=str(Path.cwd() / name))
                        with open(name + ".log", "w") as log:
                            subprocess.run([APP, "--target", "screen", "--delay-ms", "0", "--editor",
                                            "--output", Path(name + ".png").resolve()],
                                           env=env, stderr=log, check=True, timeout=180)
                        time.sleep(0.5)
        finally:
            desktop.terminate()


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("action", choices=("build", "rebuild", "measure", "verify", "pilot"))
    parser.add_argument("--only", choices=MODES, help="Isolate one mode for diagnostics")
    args = parser.parse_args()
    action = args.action
    if Path.cwd() != ROOT / "build/m21":
        parser.error("Run from build/m21")
    if action == "build":
        build()
    elif action == "rebuild":
        compile_probe()
    else:
        run(action, args.only)
