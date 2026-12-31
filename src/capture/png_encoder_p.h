#pragma once

#include <QImageWriter>

namespace screenshot::detail {

inline QString encodePng(QIODevice& device, const QImage& image, int compression) {
  QImageWriter writer(&device, "PNG");
  if (compression >= 0) {
    writer.setCompression(compression);
  }
  return writer.write(image) ? QString() : writer.errorString();
}

}  // namespace screenshot::detail
