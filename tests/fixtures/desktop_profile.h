#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QImage>
#include <QProcess>

#include <cstdio>
#include <sys/resource.h>
#include <time.h>

namespace profile {

struct Sample {
  qint64 wall;
  qint64 cpu;
  qint64 child;
  long rss;
};

inline Sample last{};

inline qint64 micros(timeval time) { return time.tv_sec * 1000000LL + time.tv_usec; }

inline Sample sample() {
  timespec time{};
  rusage app{}, children{};
  clock_gettime(CLOCK_MONOTONIC, &time);
  getrusage(RUSAGE_SELF, &app);
  getrusage(RUSAGE_CHILDREN, &children);
  return {time.tv_sec * 1000000LL + time.tv_nsec / 1000, micros(app.ru_utime) + micros(app.ru_stime),
          micros(children.ru_utime) + micros(children.ru_stime), app.ru_maxrss};
}

inline void report(const char* event, Sample value, qint64 bytes = 0) {
  std::fprintf(stderr, "m18 %s %lld %lld %lld %ld %lld\n", event, value.wall, value.cpu, value.child, value.rss, bytes);
}

inline void mark(const char* event, qint64 bytes = 0) { report(event, sample(), bytes); }

inline void result(const QImage& image) {
  const auto rgba = image.convertToFormat(QImage::Format_RGBA8888);
  const auto hash = QCryptographicHash::hash(
      QByteArrayView(reinterpret_cast<const char*>(rgba.constBits()), rgba.sizeInBytes()), QCryptographicHash::Sha256);
  std::fprintf(stderr, "pixels %d %d %s\n", image.width(), image.height(), hash.toHex().constData());
}

}  // namespace profile
