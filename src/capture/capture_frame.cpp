#include "capture_frame.h"

#include <QColorTransform>

#include <algorithm>
#include <utility>

namespace screenshot {
namespace {

QColor inSrgb(const QColor& color, const QColorTransform& transform) {
  const auto mapped = transform.map(color);
  const auto clamp = [](float channel) { return std::clamp(channel, 0.0f, 1.0f); };
  return QColor::fromRgbF(clamp(mapped.redF()), clamp(mapped.greenF()), clamp(mapped.blueF()), mapped.alphaF());
}

}  // namespace

QPointF DesktopMapping::rasterEdge(QPointF desktopEdge) const {
  QRectF bounds;
  for (const auto& output : outputs) {
    bounds = bounds.united(output.logicalBounds);
  }
  return (desktopEdge - bounds.topLeft()) * captureScale;
}

CaptureFrame::CaptureFrame(const QImage& uprightImage, std::optional<DesktopMapping> mapping)
    : image_(uprightImage.copy()), mapping_(std::move(mapping)) {}

const OutputGeometry* CaptureFrame::outputAt(QPointF point) const {
  if (!mapping_) {
    return nullptr;
  }
  const auto output = std::ranges::find_if(mapping_->outputs, [point](const auto& output) {
    const auto& bounds = output.logicalBounds;
    return point.x() >= bounds.left() && point.x() < bounds.right() && point.y() >= bounds.top() &&
           point.y() < bounds.bottom();
  });
  return output == mapping_->outputs.end() ? nullptr : &*output;
}

std::optional<QPoint> CaptureFrame::rasterPixel(QPointF point) const {
  const auto edge = mapping_->rasterEdge(point);
  if (!(edge.x() >= 0 && edge.y() >= 0 && edge.x() < image_.width() && edge.y() < image_.height())) {
    return std::nullopt;
  }
  return QPoint(static_cast<int>(edge.x()), static_cast<int>(edge.y()));
}

QColor CaptureFrame::sampleSrgb(QPointF point) const {
  if (!outputAt(point)) {
    return {};
  }
  const auto pixel = rasterPixel(point);
  if (!pixel) {
    return {};
  }
  const auto transform =
      colorSpace().isValid() ? colorSpace().transformationToColorSpace(QColorSpace::SRgb) : QColorTransform{};
  return inSrgb(image_.pixelColor(*pixel), transform);
}

QImage CaptureFrame::magnifySrgb(QPointF point) const {
  const auto* output = outputAt(point);
  if (!output) {
    return {};
  }
  const auto pixel = rasterPixel(point);
  if (!pixel) {
    return {};
  }
  const QPoint center(MagnifierSize / 2, MagnifierSize / 2);
  const QRect sample(*pixel - center, QSize(MagnifierSize, MagnifierSize));
  const auto available = sample.intersected(output->rasterBounds).intersected(image_.rect());
  QImage result(sample.size(), QImage::Format_RGBA64);
  result.fill(Qt::transparent);
  const auto transform =
      colorSpace().isValid() ? colorSpace().transformationToColorSpace(QColorSpace::SRgb) : QColorTransform{};
  for (int y = available.top(); y <= available.bottom(); ++y) {
    for (int x = available.left(); x <= available.right(); ++x) {
      result.setPixelColor(QPoint(x, y) - sample.topLeft(), inSrgb(image_.pixelColor(x, y), transform));
    }
  }
  result.setColorSpace(QColorSpace::SRgb);
  return result;
}

}  // namespace screenshot
