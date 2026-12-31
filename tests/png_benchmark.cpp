#include "png_encoder_p.h"
#include "png_output_p.h"

#include <QApplication>
#include <QBuffer>
#include <QColorSpace>
#include <QElapsedTimer>
#include <QLabel>
#include <QSaveFile>
#include <QScreen>
#include <QTextStream>

#include <memory>
#include <sys/resource.h>
#include <time.h>
#include <vector>

namespace {

qint64 threadTime() {
  timespec time{};
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time) != 0) {
    qFatal("Cannot read thread CPU clock");
  }
  return time.tv_sec * 1000000000LL + time.tv_nsec;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && QByteArray(argv[1]) == "desktop") {
    QApplication desktop(argc, argv);
    const QImage texture(QString::fromLocal8Bit(argv[2]));
    if (texture.isNull()) {
      qFatal("Cannot load desktop texture");
    }
    std::vector<std::unique_ptr<QLabel>> windows;
    for (auto* screen : desktop.screens()) {
      auto window = std::make_unique<QLabel>();
      window->setScreen(screen);
      window->setWindowTitle(screen->name());
      auto image = texture.copy(QRect(QPoint(), screen->size() * screen->devicePixelRatio()));
      image.setDevicePixelRatio(screen->devicePixelRatio());
      window->setPixmap(QPixmap::fromImage(image));
      window->showFullScreen();
      windows.push_back(std::move(window));
    }
    return desktop.exec();
  }
  QCoreApplication app(argc, argv);
  const auto args = app.arguments();
  if (args.size() != 6 || (args[1] != "copy" && args[1] != "save")) {
    qFatal("Usage: png-benchmark copy|save compression input reference output");
  }
  bool valid = false;
  const int compression = args[2].toInt(&valid);
  if (!valid || compression < -1 || compression > 100) {
    qFatal("Use -1 for the untouched default or a value from 0 to 100");
  }
  const QImage source(args[3]);
  if (source.isNull()) {
    qFatal("Cannot load fixture");
  }
  const bool copy = args[1] == "copy";
  QBuffer buffer;
  QSaveFile file(args[5]);
  QIODevice& device = copy ? static_cast<QIODevice&>(buffer) : static_cast<QIODevice&>(file);
  if (!device.open(QIODevice::WriteOnly)) {
    qFatal("Cannot open destination");
  }
  QElapsedTimer timer;
  timer.start();
  const auto cpuStart = threadTime();
  const auto error = screenshot::detail::encodePng(device, source, compression);
  const auto cpu = threadTime() - cpuStart;
  const auto wall = timer.nsecsElapsed();
  if (!error.isEmpty()) {
    qFatal("%s", qPrintable(error));
  }
  const auto bytes = device.pos();
  rusage usage{};
  if (getrusage(RUSAGE_SELF, &usage) != 0) {
    qFatal("Cannot read peak RSS");
  }
  timer.start();
  if (copy ? !screenshot::detail::handoffPng(buffer.data()).isEmpty() : !file.commit()) {
    qFatal("Clipboard handoff or commit failed");
  }
  const auto delivery = timer.nsecsElapsed();
  const auto decoded = copy ? QImage::fromData(buffer.data(), "PNG") : QImage(args[5]);
  const QImage reference(args[4]);
  if (decoded.isNull() || decoded != reference || decoded.colorSpace() != reference.colorSpace() ||
      decoded.convertToFormat(QImage::Format_RGBA64) != source.convertToFormat(QImage::Format_RGBA64) ||
      decoded.colorSpace() != source.colorSpace()) {
    qFatal("Decoded image differs from reference or source");
  }
  QTextStream(stdout) << wall << ',' << cpu << ',' << bytes << ',' << usage.ru_maxrss << ',' << delivery << '\n';
}
