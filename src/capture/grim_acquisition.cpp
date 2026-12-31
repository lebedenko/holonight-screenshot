#include "grim_acquisition.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace screenshot {
namespace {

constexpr int layoutTimeoutMs = 2000;
constexpr int captureTimeoutMs = 15000;
// Keep the same precision for grim's argument and the raster calculations.
constexpr int scalePrecision = std::numeric_limits<double>::max_digits10;

bool usesWlrOutputManagement() {
  const auto desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':');
  return desktops.contains(QStringLiteral("sway"), Qt::CaseInsensitive) ||
         desktops.contains(QStringLiteral("labwc"), Qt::CaseInsensitive);
}

QJsonObject normalizeWlrOutput(const QJsonObject& output) {
  const auto enabled = output.value("enabled");
  if (!enabled.isBool()) {
    return {};
  }
  if (!enabled.toBool()) {
    return {{"disabled", true}};
  }
  static const QStringList transforms{QStringLiteral("normal"),      QStringLiteral("90"),
                                      QStringLiteral("180"),         QStringLiteral("270"),
                                      QStringLiteral("flipped"),     QStringLiteral("flipped-90"),
                                      QStringLiteral("flipped-180"), QStringLiteral("flipped-270")};
  QJsonObject currentMode;
  const auto modes = output.value("modes").toArray();
  for (const auto& entry : modes) {
    const auto mode = entry.toObject();
    const auto current = mode.value("current");
    if (!current.isBool() || (current.toBool() && !currentMode.isEmpty())) {
      return {};
    }
    if (current.toBool()) {
      currentMode = mode;
    }
  }
  const auto position = output.value("position").toObject();
  return {{"disabled", false},
          {"name", output.value("name")},
          {"width", currentMode.value("width")},
          {"height", currentMode.value("height")},
          {"x", position.value("x")},
          {"y", position.value("y")},
          {"transform", static_cast<int>(transforms.indexOf(output.value("transform").toString()))},
          // wlr-randr prints six decimals from a Wayland 24.8 fixed-point scale.
          {"scale", std::round(output.value("scale").toDouble() * 256) / 256},
          {"identity", QJsonArray{output.value("make"), output.value("model"), output.value("serial"),
                                  currentMode.value("refresh")}}};
}

struct Layout {
  QJsonArray identity;
  DesktopMapping mapping{{}, 0};
  QSize canvas;
};

bool integerInRange(double value, int minimum, int maximum) {
  return value >= minimum && value <= maximum && std::trunc(value) == value;
}

std::optional<Layout> parseLayout(const QByteArray& json, bool wlr) {
  const auto monitors = QJsonDocument::fromJson(json).array();
  QSet<QString> names;
  QSet<int> ids;
  QList<QJsonObject> active;
  for (const auto& monitor : monitors) {
    const auto object = wlr ? normalizeWlrOutput(monitor.toObject()) : monitor.toObject();
    const auto disabled = object.value("disabled");
    if (!disabled.isBool()) {
      return std::nullopt;
    }
    if (!disabled.toBool()) {
      active.append(object);
    }
  }
  std::ranges::sort(active, {}, [](const QJsonObject& object) { return object.value("name").toString(); });

  Layout layout;
  QRectF bounds;
  constexpr int max = std::numeric_limits<int>::max();
  constexpr int min = std::numeric_limits<int>::min();
  for (const auto& object : std::as_const(active)) {
    const auto name = object.value("name").toString();
    const auto id = object.value("id").toDouble(-1);
    const auto width = object.value("width").toDouble(-1);
    const auto height = object.value("height").toDouble(-1);
    const auto x = object.value("x").toDouble(NAN);
    const auto y = object.value("y").toDouble(NAN);
    const auto transform = object.value("transform").toDouble(-1);
    const auto scale = object.value("scale").toDouble();
    if (name.isEmpty() || names.contains(name) || !integerInRange(width, 1, max) || !integerInRange(height, 1, max) ||
        !integerInRange(x, min, max) || !integerInRange(y, min, max) || !integerInRange(transform, 0, 7) ||
        !std::isfinite(scale) || scale <= 0 ||
        (!wlr &&
         (!integerInRange(id, 0, max) || ids.contains(static_cast<int>(id)) ||
          object.value("mirrorOf").toString() != QStringLiteral("none") || !object.value("dpmsStatus").toBool()))) {
      return std::nullopt;
    }
    names.insert(name);
    if (!wlr) {
      ids.insert(static_cast<int>(id));
    }
    const auto rotation = static_cast<int>(transform);
    const bool swapped = rotation % 2 != 0;
    // wlroots uses the integer effective resolution for the output layout box.
    const auto logicalDimension = [wlr, scale](double pixels) {
      return wlr ? std::trunc(pixels / scale) : std::round(pixels / scale);
    };
    const auto logicalWidth = logicalDimension(swapped ? height : width);
    const auto logicalHeight = logicalDimension(swapped ? width : height);
    if (!integerInRange(logicalWidth, 1, max) || !integerInRange(logicalHeight, 1, max)) {
      return std::nullopt;
    }
    const QRectF logical(x, y, logicalWidth, logicalHeight);
    if (wlr && std::ranges::any_of(layout.mapping.outputs, [&logical](const auto& output) {
          return logical.intersects(output.logicalBounds);
        })) {
      return std::nullopt;
    }
    bounds = bounds.united(logical);
    layout.mapping.outputs.append({name, logical, static_cast<OutputTransform>(rotation), scale, {}});
    layout.mapping.captureScale = std::max(layout.mapping.captureScale, scale);
    layout.identity.append(QJsonArray{name, id, width, height, x, y, transform, scale, object.value("identity")});
  }

  const auto scale = layout.mapping.captureScale;
  const auto width = std::trunc(bounds.width() * scale);
  const auto height = std::trunc(bounds.height() * scale);
  if (!integerInRange(width, 1, max) || !integerInRange(height, 1, max)) {
    return std::nullopt;
  }
  layout.canvas = QSize(static_cast<int>(width), static_cast<int>(height));
  for (auto& output : layout.mapping.outputs) {
    const auto start = (output.logicalBounds.topLeft() - bounds.topLeft()) * scale;
    const auto end = (output.logicalBounds.bottomRight() - bounds.topLeft()) * scale;
    // grim composites outwards from the output edges into a truncated canvas.
    const auto left = static_cast<int>(std::floor(start.x()));
    const auto top = static_cast<int>(std::floor(start.y()));
    const auto right = static_cast<int>(std::min(std::ceil(end.x()), width));
    const auto bottom = static_cast<int>(std::min(std::ceil(end.y()), height));
    output.rasterBounds = QRect(left, top, right - left, bottom - top);
  }
  return layout;
}

QString focusedSwayWindow(const QJsonObject& node) {
  if (node.value("focused").toBool()) {
    return node.value("foreign_toplevel_identifier").toString();
  }
  for (const auto* children : {"nodes", "floating_nodes"}) {
    const auto childNodes = node.value(children).toArray();
    for (const auto& child : childNodes) {
      const auto id = focusedSwayWindow(child.toObject());
      if (!id.isEmpty()) {
        return id;
      }
    }
  }
  return {};
}

}  // namespace

GrimAcquisition::GrimAcquisition() : GrimAcquisition(usesWlrOutputManagement()) {}

GrimAcquisition::GrimAcquisition(const CaptureSession& session, CaptureTarget target, QString windowId)
    : GrimAcquisition(session.capabilities().wlrLayout) {
  session_ = &session;
  target_ = target;
  windowId_ = std::move(windowId);
}

GrimAcquisition::GrimAcquisition(bool wlr) : wlr_(wlr) {
  process_.setProcessChannelMode(QProcess::SeparateChannels);
  timeout_.setSingleShot(true);
  timeout_.setTimerType(Qt::PreciseTimer);
  connect(&timeout_, &QTimer::timeout, this, [this] {
    if (stage_ == Stage::Verifying && target_ == CaptureTarget::Area) {
      fail(QStringLiteral("Could not verify the monitor layout during region selection. "
                          "%1 timed out. Start a new capture once the displays are ready.")
               .arg(process_.program()));
    } else {
      fail(QStringLiteral("%1 timed out.").arg(process_.program()));
    }
  });
  connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (stage_ == Stage::Done && error == QProcess::FailedToStart) {
      publishFailure();
    } else {
      fail(QStringLiteral("%1: %2").arg(process_.program(), process_.errorString()));
    }
  });
  connect(&process_, &QProcess::finished, this, &GrimAcquisition::finished);
}

void GrimAcquisition::start(CursorPolicy cursor) {
  if (stage_ != Stage::Ready) {
    return;
  }
  cursor_ = cursor;
  if (target_ == CaptureTarget::Window) {
    if (!session_->containsWindow(windowId_)) {
      fail(QStringLiteral("The selected window closed before capture."));
    } else {
      captureWindow();
    }
    return;
  }
  if (target_ == CaptureTarget::ActiveWindow) {
    stage_ = Stage::Focus;
    switch (session_->capabilities().focus) {
      case FocusLookup::Hyprland:
        run(QStringLiteral("hyprctl"), {QStringLiteral("-j"), QStringLiteral("activewindow")}, layoutTimeoutMs);
        break;
      case FocusLookup::Sway:
        run(QStringLiteral("swaymsg"), {QStringLiteral("-r"), QStringLiteral("-t"), QStringLiteral("get_tree")},
            layoutTimeoutMs);
        break;
      case FocusLookup::HoloNight:
      case FocusLookup::None:
        fail(QStringLiteral("Active window lookup is unavailable in this session."));
        break;
    }
    return;
  }
  stage_ = Stage::Before;
  // Portal requests have no launcher session. Discover just the output
  // source on Qt's connection without enumerating application windows.
  if (!session_ && wlr_ && !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
    desktopSession_ = std::make_unique<CaptureSession>();
    session_ = desktopSession_.get();
    connect(session_, &CaptureSession::discovered, this, [this] {
      if (stage_ == Stage::Before) queryLayout();
    });
    desktopSession_->discoverDesktop();
    return;
  }
  queryLayout();
}

void GrimAcquisition::captureWindow() {
  QStringList arguments{QStringLiteral("-t"), QStringLiteral("png"), QStringLiteral("-T"), windowId_};
  if (cursor_ == CursorPolicy::Include) {
    arguments.append(QStringLiteral("-c"));
  }
  arguments.append(QStringLiteral("-"));
  stage_ = Stage::Window;
  run(QStringLiteral("grim"), arguments, captureTimeoutMs);
}

void GrimAcquisition::queryLayout() {
  if (wlr_) {
    run(QStringLiteral("wlr-randr"), {QStringLiteral("--json")}, layoutTimeoutMs);
  } else {
    run(QStringLiteral("hyprctl"), {QStringLiteral("-j"), QStringLiteral("monitors")}, layoutTimeoutMs);
  }
}

void GrimAcquisition::verifyLayout() {
  if (stage_ == Stage::Done && !layout_.isEmpty() && process_.state() == QProcess::NotRunning) {
    stage_ = Stage::Verifying;
    queryLayout();
  }
}

void GrimAcquisition::cancel() {
  pendingFailure_.clear();
  stop();
}

void GrimAcquisition::stop() {
  stage_ = Stage::Done;
  timeout_.stop();
  png_.clear();
  desktopFrame_.reset();
  if (snapshot_) snapshot_->cancel();
  if (process_.state() != QProcess::NotRunning) {
    process_.kill();
  }
  if (process_.isOpen()) {
    process_.readAllStandardOutput();
    process_.readAllStandardError();
  }
}

void GrimAcquisition::run(const QString& program, const QStringList& arguments, int timeoutMs) {
  timeout_.start(timeoutMs);
  process_.start(program, arguments, QIODevice::ReadOnly);
}

void GrimAcquisition::fail(const QString& reason) {
  if (stage_ != Stage::Done) {
    layoutFailure_ = stage_ == Stage::Verifying;
    pendingFailure_ = reason;
    stop();
    if (process_.state() == QProcess::NotRunning) {
      publishFailure();
    }
  }
}

void GrimAcquisition::publishFailure() {
  const auto reason = std::exchange(pendingFailure_, {});
  if (!reason.isEmpty()) {
    if (layoutFailure_) {
      emit layoutVerificationFailed(reason);
    } else {
      emit failed(reason);
    }
  }
}

void GrimAcquisition::finished(int exitCode, QProcess::ExitStatus status) {
  auto data = process_.readAllStandardOutput();
  const auto diagnostic = QString::fromLocal8Bit(process_.readAllStandardError()).trimmed();
  if (stage_ == Stage::Done) {
    publishFailure();
    return;
  }
  timeout_.stop();
  if (status != QProcess::NormalExit || exitCode != 0) {
    if (stage_ == Stage::Window && target_ == CaptureTarget::Window && !session_->containsWindow(windowId_)) {
      fail(QStringLiteral("The selected window closed before capture completed."));
    } else {
      fail(QStringLiteral("%1 failed (exit %2). %3").arg(process_.program()).arg(exitCode).arg(diagnostic).trimmed());
    }
    return;
  }
  if (stage_ == Stage::Focus) {
    const auto document = QJsonDocument::fromJson(data);
    if (!document.isObject()) {
      fail(QStringLiteral("The compositor returned an invalid focus response."));
      return;
    }
    windowId_ = session_->capabilities().focus == FocusLookup::Hyprland ? document.object().value("stableId").toString()
                                                                        : focusedSwayWindow(document.object());
    if (windowId_.isEmpty()) {
      fail(QStringLiteral("There is no focused window with a capture ID."));
    } else {
      captureWindow();
    }
    return;
  }
  if (stage_ == Stage::Window) {
    const auto image = QImage::fromData(data, "PNG");
    if (image.isNull()) {
      fail(QStringLiteral("grim returned an invalid window PNG."));
    } else {
      cancel();
      emit captured(CaptureFrame(image));
    }
    return;
  }
  if (stage_ == Stage::Capture) {
    png_ = std::move(data);
    stage_ = Stage::After;
    queryLayout();
    return;
  }

  auto layout = parseLayout(data, wlr_);
  if (!layout) {
    fail(QStringLiteral("Invalid or unsupported monitor layout."));
    return;
  }
  if (stage_ == Stage::Before) {
    layout_ = std::move(layout->identity);
    mapping_ = std::move(layout->mapping);
    canvas_ = layout->canvas;
    if (session_ && session_->capabilities().desktopSnapshot) {
      stage_ = Stage::Capture;
      snapshot_ = session_->desktopAcquisition();
      connect(snapshot_.get(), &DesktopAcquisition::failed, this, &GrimAcquisition::fail);
      connect(snapshot_.get(), &DesktopAcquisition::captured, this, [this](const CaptureFrame& frame) {
        if (stage_ != Stage::Capture) return;
        desktopFrame_ = frame;
        stage_ = Stage::After;
        queryLayout();
      });
      snapshot_->start(cursor_);
      return;
    }
    // Skip compression for the temporary desktop PNG sent over the local pipe.
    QStringList arguments{QStringLiteral("-s"), QString::number(mapping_.captureScale, 'g', scalePrecision),
                          QStringLiteral("-t"), QStringLiteral("png"),
                          QStringLiteral("-l"), QStringLiteral("0")};
    if (cursor_ == CursorPolicy::Include) {
      arguments.append(QStringLiteral("-c"));
    }
    arguments.append(QStringLiteral("-"));
    stage_ = Stage::Capture;
    run(QStringLiteral("grim"), arguments, captureTimeoutMs);
    return;
  }

  if (layout->identity != layout_) {
    fail(stage_ == Stage::Verifying ? QStringLiteral("Monitor layout changed during region selection.")
                                    : QStringLiteral("Monitor layout changed during capture."));
    return;
  }
  if (stage_ == Stage::Verifying) {
    stage_ = Stage::Done;
    emit layoutVerified();
    return;
  }
  if (desktopFrame_) {
    if (desktopFrame_->image().size() != canvas_) {
      fail(QStringLiteral("Desktop capture returned an unexpected canvas size."));
      return;
    }
    auto frame = std::move(*desktopFrame_);
    frame.mapping_ = std::move(mapping_);
    cancel();
    emit captured(frame);
    return;
  }
  const auto image = QImage::fromData(png_, "PNG");
  if (image.isNull() || image.size() != canvas_) {
    fail(QStringLiteral("grim returned an invalid PNG or unexpected canvas size."));
    return;
  }
  cancel();
  emit captured(CaptureFrame(image, std::move(mapping_)));
}

}  // namespace screenshot
