#pragma once
// Included only in the isolated workflow.cpp by canvas_probe.py.
#include "editor_document.h"

#include <QColorSpace>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProcess>
#include <QQuickPaintedItem>
#include <QQuickWindow>
#include <QRegion>
#include <QTest>
#include <QTimer>

#include <cstring>
#include <sys/resource.h>

namespace screenshot {

class CanvasProbe : public QQuickPaintedItem {
  using Doc = EditorDocument;
  using Mark = Doc::Mark;

  struct Sample {
    int revision = -1;
    qint64 paint = 0;
    qint64 pixels = 0;
    bool fallback = false;
  };
  static inline Sample sample_ = {-1, 0, 0, false};
  Doc* doc_ = nullptr;
  QImage under_;
  QImage tiled_;
  QRect previous_;
  qsizetype active_ = -1;
  bool full_ = true;
  bool reference_ = false;
  int referencePaints_ = 0;
  bool checking_ = qgetenv("M21_RUN") == "verify";
  bool tiles_ = qgetenv("M21_MODE") == "tiles";
  QImage surface_;
  QColorSpace profile_;
  QRegion pending_;
  static inline QImage providerImage_;
  static inline qint64 setup_ = 0;
  static inline int fallbacks_ = 0;

  static bool vector(const Mark& mark) {
    return mark.tool == Doc::Pen || mark.tool == Doc::Rectangle || mark.tool == Doc::Ellipse ||
           mark.tool == Doc::Line || mark.tool == Doc::Arrow;
  }

  QRect footprint(const Mark& mark) const {
    // Include arrow wings, round caps, joins and a two-pixel raster fringe.
    const auto margin = mark.style.value("width").toInt() / 2.0 + 2;
    auto bounds = mark.path().controlPointRect().united(mark.bounds());
    if (mark.points.size() == 1) {
      bounds = QRectF(mark.points.front(), QSizeF(0, 0));
    }
    return bounds.adjusted(-margin, -margin, margin, margin).toAlignedRect().intersected(doc_->view());
  }

  void invalidate() {
    under_ = {};
    previous_ = {};
    active_ = -1;
    full_ = true;
    pending_ = {};
    update();
  }

  void changed() {
    const auto& marks = doc_->state_.marks;
    const auto& gesture = doc_->gesture_;
    if (!gesture || doc_->cropping() || doc_->editingText() || doc_->original_.depth() > 32 ||
        !std::all_of(marks.begin(), marks.end(), vector)) {
      invalidate();
      return;
    }
    const auto index = gesture->drawing ? marks.size() - 1 : doc_->selected_;
    if (index < 0 || index >= marks.size()) {
      invalidate();
      return;
    }
    if (active_ == -1) {
      active_ = index;
      if (!tiles_) {
        QElapsedTimer setup;
        setup.start();
        under_ = doc_->original_.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (qsizetype i = 0; i < index; ++i) {
          marks[i].paint(under_);
        }
        setup_ += setup.nsecsElapsed();
      }
      if (!gesture->drawing) {
        previous_ = footprint(gesture->before.marks[index]);
      }
    }
    full_ = false;
    const auto current = footprint(marks[index]);
    for (const auto& rect : {previous_, current}) {
      if (rect.isEmpty()) {
        continue;
      }
      if (tiles_) {
        constexpr int tile = 256;
        for (int y = rect.top() / tile * tile; y <= rect.bottom(); y += tile) {
          for (int x = rect.left() / tile * tile; x <= rect.right(); x += tile) {
            const auto area = QRect(x, y, tile, tile).intersected(doc_->view());
            pending_ += area;
            update(area.translated(-doc_->view().topLeft()));
          }
        }
      } else {
        pending_ += rect;
        update(rect.translated(-doc_->view().topLeft()));
      }
    }
    previous_ = current;
    if (pending_.isEmpty()) invalidate();
  }

  QImage compose(QRect area) const {
    const auto& marks = doc_->state_.marks;
    auto patch = (tiles_ ? doc_->original_ : under_).copy(area).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (qsizetype i = tiles_ ? 0 : active_; i < marks.size(); ++i) {
      if (footprint(marks[i]).intersects(area)) {
        auto mark = marks[i];
        mark.points.translate(-area.topLeft());
        mark.paint(patch);
      }
    }
    if (patch.colorSpace().isValid() && patch.colorSpace() != QColorSpace::SRgb) {
      patch.convertToColorSpace(QColorSpace::SRgb);
    }
    return patch;
  }

 public:
  CanvasProbe() { setFillColor(QColor()); }
  static bool incremental() { return qgetenv("M21_MODE") != "provider"; }
  static void provider(const Doc& doc, qint64 paint, const QImage& image) {
    if (qgetenv("M21_RUN") == "verify") {
      providerImage_ = image;
    }
    sample_ = {doc.revision(), paint, qint64(doc.view().width()) * doc.view().height(), false};
  }

  void paint(QPainter* painter) override {
    if (!doc_) {
      return;
    }
    QElapsedTimer timer;
    timer.start();
    const auto view = doc_->view();
    // The texture is already in source pixels after the QML DPR adjustment.
    painter->resetTransform();
    const auto clip =
        painter->hasClipping() ? painter->clipBoundingRect().toAlignedRect() : QRect(QPoint(), view.size());
    const auto dirty = clip.translated(view.topLeft()).intersected(view);
    painter->setCompositionMode(QPainter::CompositionMode_Source);
    qint64 pixels = 0;
    if (reference_) ++referencePaints_;
    if (full_ || reference_) {
      const auto image = doc_->render(true);
      profile_ = image.colorSpace();
      if (tiles_) {
        tiled_ = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
      }
      painter->drawImage(QPoint(), image);
      if (doc_->busy() && !reference_) {
        ++fallbacks_;
      }
      pixels = qint64(view.width()) * view.height();
    } else if (!tiles_) {
      const auto patch = compose(dirty);
      profile_ = patch.colorSpace();
      painter->drawImage(clip.topLeft(), patch);
      pixels = qint64(dirty.width()) * dirty.height();
    } else {
      // Qt clears the bounding rectangle of coalesced updates, including gaps.
      // Retain unchanged pixels between dirty tiles in source coordinates.
      QPainter cache(&tiled_);
      cache.setCompositionMode(QPainter::CompositionMode_Source);
      constexpr int tile = 256;
      for (int y = dirty.top() / tile * tile; y <= dirty.bottom(); y += tile) {
        for (int x = dirty.left() / tile * tile; x <= dirty.right(); x += tile) {
          const auto area = QRect(x, y, tile, tile).intersected(view);
          if (!pending_.intersects(area)) {
            continue;
          }
          const auto patch = compose(area);
          profile_ = patch.colorSpace();
          cache.drawImage(area.topLeft() - view.topLeft(), patch);
          pixels += qint64(area.width()) * area.height();
        }
      }
      cache.end();
      painter->drawImage(clip.topLeft(), tiled_, clip);
    }
    pending_ = {};
    sample_ = {doc_->revision(), timer.nsecsElapsed() + setup_, pixels, full_ && doc_->busy()};
    setup_ = 0;
    if (checking_) {
      auto* surface = dynamic_cast<QImage*>(painter->device());
      if (surface) {
        surface_ = surface->copy();
      } else if (auto* pixmap = dynamic_cast<QPixmap*>(painter->device())) {
        surface_ = pixmap->toImage().copy();
        surface_.setDevicePixelRatio(1);
      } else {
        qFatal("Unexpected device type %d", painter->device()->devType());
      }
    }
  }
  static bool samePixels(const QImage& a, const QImage& b) {
    if (a.size() != b.size() || a.format() != b.format()) {
      return false;
    }
    for (int y = 0; y < a.height(); ++y) {
      if (std::memcmp(a.constScanLine(y), b.constScanLine(y), a.width() * 4) != 0) {
        return false;
      }
    }
    return true;
  }

  static void edgeCases(QQuickItem* canvas, Doc& doc, const QImage& original, auto& frame) {
    const int seam = original.width() / 2;
    const QPointF start(seam - 107.5, 1001.25);
    const QPointF end(seam + 122.5, 1164.75);
    auto image = original.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::DisplayP3);
    {
      QPainter painter(&image);
      painter.setCompositionMode(QPainter::CompositionMode_Source);
      painter.fillRect(QRect(seam - 220, 800, 420, 400), QColor(15, 35, 55, 96));
    }
    frame("reset", [&] {
      canvas->setProperty("zoomIndex", 0);
      doc.reset(image);
    });
    frame("crop", [&] {
      doc.startCrop();
      doc.begin({seam - 507., 511}, 2);
      doc.finish({seam + 507., 1549});
      doc.applyCrop();
    });
    if (doc.crop() != QRect(seam - 507, 511, 1014, 1038)) {
      qFatal("Unexpected crop");
    }
    for (int zoom : {0, 4}) {
      canvas->setProperty("zoomIndex", zoom);
      for (auto tool : {Doc::Pen, Doc::Rectangle, Doc::Ellipse, Doc::Line, Doc::Arrow}) {
        frame("style", [&] {
          doc.setTool(tool);
          doc.setPropertyValue("width", 46);
          doc.setPropertyValue("color", QColor(220, 25, 100, 160));
          doc.setPropertyValue("fill", QColor(30, 200, 240, 75));
        });
        frame("start", [&] { doc.begin(start, 2); });
        frame("step", [&] { doc.move(end); });
        frame("cross", [&] { doc.move({seam - 448.25, 550.5}); });
        frame("cancel", [&] { doc.cancelGesture(); });
        frame("restart", [&] { doc.begin(start, 2); });
        frame("repeat", [&] { doc.move(end); });
        frame("commit", [&] { doc.finish(end); });
        frame("undo", [&] { doc.undo(); });
        frame("redo", [&] { doc.redo(); });
      }
    }
    frame("text", [&] {
      doc.setTool(Doc::AnnotationBox);
      doc.begin(start, 2);
      doc.finish(end);
      doc.updateCalloutText("Draft");
    });
    frame("cancel-text", [&] { doc.cancelText(); });
    frame("blur", [&] {
      doc.setTool(Doc::Blur);
      doc.begin(start, 2);
      doc.finish(end);
    });
    frame("redact", [&] {
      doc.setPropertyValue("redact", true);
      doc.begin({seam - 45., 925}, 2);
      doc.finish({seam + 90., 1075});
    });
    frame("fallback-start", [&] {
      doc.setTool(Doc::Arrow);
      doc.begin(start, 2);
    });
    frame("fallback-move", [&] { doc.move(end); });
    frame("fallback-end", [&] { doc.finish(end); });
    if (doc.render().pixelColor(seam - doc.crop().x(), 1000 - doc.crop().y()) != Qt::black) {
      qFatal("Redaction was not opaque");
    }
  }

  static void run(QQuickWindow* win, Doc& doc, Workflow* workflow, const QString& path) {
    auto* probe = dynamic_cast<CanvasProbe*>(win->findChild<QQuickItem*>("probe"));
    auto* viewport = win->findChild<QQuickItem*>("editor-viewport");
    if (!probe || !viewport || !QTest::qWaitForWindowExposed(win) ||
        win->rendererInterface()->graphicsApi() != QSGRendererInterface::Software) {
      qFatal("Expected exposed software editor: probe %p viewport %p exposed %d api %d", probe, viewport,
             win->isExposed(), int(win->rendererInterface()->graphicsApi()));
    }
    const bool verify = probe->checking_;
    const bool layered = qgetenv("M21_CASE") == "layered";
    const auto original = doc.original_;
    if (original.size() != QSize(3840 * qEnvironmentVariableIntValue("WLR_HEADLESS_OUTPUTS"), 2160)) {
      qFatal("Wrong desktop size");
    }
    probe->doc_ = &doc;
    if (incremental()) {
      connect(&doc, &Doc::changed, probe, &CanvasProbe::changed);
    }
    auto frame = [&](const char* label, auto action) {
      QEventLoop loop;
      QElapsedTimer timer;
      qint64 elapsed = 0;
      const auto connection = connect(
          win, &QQuickWindow::afterFrameEnd, &loop,
          [&] {
            if (sample_.revision == doc.revision()) {
              elapsed = timer.nsecsElapsed();
              loop.quit();
            }
          },
          Qt::DirectConnection);
      QTimer::singleShot(5000, &loop, &QEventLoop::quit);
      timer.start();
      action();
      if (!elapsed) {
        loop.exec();
      }
      disconnect(connection);
      if (!elapsed) {
        qFatal("No frame for %s, revision %d, painted %d", label, doc.revision(), sample_.revision);
      }
      const auto result = sample_;
      if (verify) {
        const auto reference = doc.render(true);
        if (incremental()) {
          const auto expected = reference.convertToFormat(QImage::Format_ARGB32_Premultiplied);
          if (probe->profile_ != reference.colorSpace() || probe->surface_.size() != expected.size() ||
              !samePixels(probe->surface_.convertToFormat(expected.format()), expected)) {
            qInfo() << probe->surface_.size() << probe->surface_.format() << expected.size() << reference.format()
                    << probe->profile_ << reference.colorSpace() << win->devicePixelRatio();
            const auto actual = probe->surface_.convertToFormat(expected.format());
            for (int y = 0; y < expected.height(); ++y) {
              for (int x = 0; x < expected.width(); ++x) {
                if (actual.pixel(x, y) != expected.pixel(x, y)) {
                  qFatal("Canvas mismatch at %s, revision %d (%d,%d) %08x vs %08x", label, doc.revision(), x, y,
                         actual.pixel(x, y), expected.pixel(x, y));
                }
              }
            }
            qFatal("Canvas profile mismatch");
          }
          const auto display = win->grabWindow();
          if (display.isNull()) {
            qFatal("Missing display");
          }
          const auto count = probe->referencePaints_;
          probe->reference_ = true;
          probe->update();
          const auto full = win->grabWindow();
          probe->reference_ = false;
          if (probe->referencePaints_ == count || display != full) {
            qFatal("Display mismatch at %s, revision %d", label, doc.revision());
          }
        } else if (providerImage_ != reference || providerImage_.colorSpace() != reference.colorSpace()) {
          qFatal("Provider mismatch at %s", label);
        }
      }
      qInfo() << "frame" << label << elapsed << result.paint << result.pixels << result.fallback;
    };
    auto draw = [&](Doc::Tool tool, QPointF start, QPointF end, QColor color) {
      doc.setTool(tool);
      doc.setPropertyValue("color", color);
      doc.setPropertyValue("fill", color);
      doc.begin(start, 2);
      doc.finish(end);
    };
    if (layered) {
      draw(Doc::Ellipse, {1660, 730}, {1850, 900}, QColor(20, 50, 250, 120));
    }
    frame("ready", [&] {
      doc.setTool(Doc::Rectangle);
      doc.setPropertyValue("fill", QColor(Qt::transparent));
      if (incremental()) probe->invalidate();
    });
    auto* canvas = viewport->parentItem();
    const auto center = viewport->mapToScene(viewport->boundingRect().center()).toPoint();
    frame("zoom", [&] { QTest::keyClick(win, Qt::Key_Plus, Qt::ControlModifier); });
    if (canvas->property("zoomIndex").toInt() == 0) {
      qFatal("No zoom");
    }
    const auto beforePan = viewport->property("contentX").toDouble();
    frame("pan", [&] {
      QTest::mousePress(win, Qt::MiddleButton, {}, center);
      QTest::mouseMove(win, center - QPoint(20, 20));
      QTest::mouseRelease(win, Qt::MiddleButton, {}, center - QPoint(20, 20));
    });
    if (std::abs(viewport->property("contentX").toDouble() - beforePan - 20) > 1) {
      qFatal("Expected a 20-pixel pan");
    }
    frame("draw-start", [&] { doc.begin({1720, 800}, 2); });
    for (int i = 1; i <= 5; ++i) {
      frame("draw", [&] { doc.move({1720. + 20 * i, 800. + 10 * i}); });
    }
    frame("draw-end", [&] { doc.finish({1820, 850}); });
    if (layered) {
      frame("above", [&] { draw(Doc::Rectangle, {1760, 815}, {1950, 970}, QColor(20, 210, 60, 100)); });
    }
    frame("select", [&] { doc.setTool(Doc::Select); });
    frame("move-start", [&] { doc.begin({1720, 800}, 3); });
    frame("move", [&] { doc.move({1740, 820}); });
    frame("move-end", [&] { doc.finish({1740, 820}); });
    frame("resize-start", [&] { doc.beginAnnotationResize({1840, 870}, Qt::RightEdge | Qt::BottomEdge); });
    frame("resize", [&] { doc.move({1880, 890}); });
    frame("resize-end", [&] { doc.finish({1880, 890}); });
    if (doc.selectionBox() != QRectF(1740, 820, 140, 70) || (layered && doc.selected_ != 1)) {
      qFatal("Wrong selection");
    }
    frame("width", [&] { doc.setPropertyValue("width", 9); });
    auto* swatch = win->findChild<QObject*>("editor-swatch-color");
    auto* popup = win->findChild<QObject*>("editor-color-dialog");
    if (!swatch || !popup || !QMetaObject::invokeMethod(swatch, "clicked")) {
      qFatal("Missing color popover");
    }
    QTest::qWait(160);
    if (!popup->property("visible").toBool() || !QMetaObject::invokeMethod(popup, "close")) {
      qFatal("Color popover failed");
    }
    QTest::qWait(140);
    frame("history", [&] {
      for (int i = 0; i < 40; ++i) {
        doc.setPropertyValue("width", 5 + i % 10);
      }
    });
    qInfo() << "fallbacks" << fallbacks_;
    if (verify) {
      auto exportCheck = [&] {
        const auto reference = doc.render();
        canvas->forceActiveFocus();
        for (auto key : {Qt::Key_C, Qt::Key_S}) {
          QTest::keyClick(win, key, Qt::ControlModifier);
          if (!workflow->exporting()) {
            qFatal("Shortcut failed");
          }
          QTimer::singleShot(60, win, [win] { QTest::keyClick(win, Qt::Key_Plus, Qt::ControlModifier); });
          if (!QTest::qWaitFor([&] { return !workflow->exporting(); }, 30000)) {
            qFatal("Export timeout");
          }
          QImage decoded;
          if (key == Qt::Key_C) {
            QProcess paste;
            paste.start("wl-paste", {"--type", "image/png"});
            if (!paste.waitForFinished(10000) || paste.exitCode() != 0) {
              qFatal("Clipboard unavailable");
            }
            decoded.loadFromData(paste.readAllStandardOutput());
          } else {
            decoded.load(path);
          }
          if (decoded.isNull() || decoded.colorSpace() != reference.colorSpace() ||
              decoded.convertToFormat(QImage::Format_RGBA8888) != reference.convertToFormat(QImage::Format_RGBA8888)) {
            qFatal("Export mismatch %d, size %d, profile %d", key, decoded.size() == reference.size(),
                   decoded.colorSpace() == reference.colorSpace());
          }
          qInfo() << "export" << (key == Qt::Key_C ? "copy" : "save") << decoded.size();
        }
      };
      exportCheck();
      edgeCases(canvas, doc, original, frame);
      exportCheck();
      qInfo() << "total-fallbacks" << fallbacks_;
      if (incremental() && fallbacks_ != 3) qFatal("Unexpected fallback count");
    }
    struct rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    qInfo() << "rss" << usage.ru_maxrss;
    QCoreApplication::exit(0);
  }
};
}  // namespace screenshot
