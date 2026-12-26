#include "region_overlay.h"

#include "grim_acquisition.h"

#include <QFile>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>

namespace screenshot {

namespace {

bool writeFixture(const QString& path, const QByteArray& data) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() &&
         file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

constexpr auto monitor = R"([{"id":0,"name":"test","width":8,"height":8,"x":0,"y":0,
  "transform":0,"scale":1,"disabled":false,"dpmsStatus":true,"mirrorOf":"none"}])";

}  // namespace

class RegionOverlayTest final : public QObject {
  Q_OBJECT

  static void prepareFixtures(const QTemporaryDir& fixtures) {
    QVERIFY(fixtures.isValid());
    QVERIFY(writeFixture(fixtures.filePath("layout.json"), monitor));
    constexpr auto hyprctl =
        "#!/bin/sh\n"
        "while [ -f \"${0%/*}/hold-layout\" ]; do /bin/sleep 0.01; done\n"
        "exec /bin/cat \"${0%/*}/layout.json\"\n";
    QVERIFY(writeFixture(fixtures.filePath("hyprctl"), hyprctl));
    QVERIFY(writeFixture(fixtures.filePath("grim"), "#!/bin/sh\nexec /bin/cat \"${0%/*}/frame.png\"\n"));
    QImage fixture(8, 8, QImage::Format_RGB32);
    fixture.fill(Qt::blue);
    QVERIFY(fixture.save(fixtures.filePath("frame.png")));
    qputenv("PATH", QFile::encodeName(fixtures.path()));
    qputenv("XDG_CURRENT_DESKTOP", "Hyprland");
  }

 private slots:
  void liveOverlayPalette() {
    DesktopMapping mapping;
    QRect bounds;
    for (const auto* screen : QGuiApplication::screens()) {
      bounds |= screen->geometry();
      mapping.captureScale = std::max(mapping.captureScale, screen->devicePixelRatio());
      mapping.outputs.append(
          {screen->name(), QRectF(screen->geometry()), OutputTransform::Normal, screen->devicePixelRatio(), {}});
    }
    for (auto& output : mapping.outputs) {
      output.rasterBounds =
          QRectF(mapping.rasterEdge(output.logicalBounds.topLeft()), output.logicalBounds.size() * mapping.captureScale)
              .toRect();
    }
    QImage image(bounds.size() * mapping.captureScale, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
      for (int x = 0; x < image.width(); ++x) {
        const Qt::GlobalColor bands[] = {Qt::black, Qt::white, Qt::magenta, (x + y) % 2 ? Qt::red : Qt::cyan};
        image.setPixelColor(x, y, bands[4 * x / image.width()]);
      }
    }
    const CaptureFrame frame(image, mapping);
    GrimAcquisition acquisition;
    RegionOverlay overlay(frame, acquisition, RegionOverlay::Mode::SelectionOnly);
    overlay.openViews();
    if (QGuiApplication::platformName() == "offscreen") {
      overlay.surfaces_.front().view->resize(bounds.size());
    }
    QTRY_VERIFY(overlay.ready_);
    overlay.layoutTimer_.stop();
    const auto crop = bounds.adjusted(32, 60, -32, -150);
    auto& selection = overlay.selection_;
    QVERIFY(selection.begin(crop.topLeft(), frame));
    selection.release(crop.bottomRight());
    selection.setTool(RegionSelection::Tool::Pen);
    selection.setColor(Qt::yellow);
    const auto start = crop.topLeft() + QPoint(20, 20);
    QVERIFY(selection.begin(start, frame));
    selection.release(start + QPoint(40, 40));
    QVERIFY(selection.canUndo());
    overlay.redraw();
    const auto annotated = selection.confirm(frame);
    QVERIFY(annotated != image.copy(selection.cropRect(frame)));
    for (const auto& surface : overlay.surfaces_) {
      auto* preview = surface.view->rootObject();
      auto* palette = preview->property("palette").value<QObject*>();
      auto* strip = preview->findChild<QQuickItem*>("region-selection-actions");
      auto* action = preview->findChild<QQuickItem*>("region-primary-action");
      QVERIFY(palette && strip && action);
      const auto position = strip->position();
      const auto visible = preview->property("visibleCrop");
      for (const bool dark : {false, true}) {
        const QColor fill(dark ? Qt::black : Qt::white);
        const QColor ink(dark ? Qt::white : Qt::black);
        QVERIFY(palette->setProperty("button", fill));
        QVERIFY(palette->setProperty("buttonText", ink));
        QVERIFY(palette->setProperty("accent", ink));
        QCOMPARE(strip->property("color").value<QColor>(), fill);
        QCOMPARE(strip->position(), position);
        QCOMPARE(preview->property("visibleCrop"), visible);
        QVERIFY(action->isEnabled());
        QCOMPARE(preview->property("activeColor").value<QColor>(), QColor(Qt::yellow));
        QCOMPARE(selection.confirm(frame), annotated);
        const auto snapshot = surface.view->grabWindow();
        QVERIFY(!snapshot.isNull());
        const auto scrim = preview->property("selectionScrim").value<QColor>();
        QVERIFY(scrim.alpha() > 0 && scrim.alpha() < 255);
        const auto scale = snapshot.devicePixelRatio();
        const int top = qRound(60 * scale);
        for (int x = 70; x < preview->width() - 32; x += 97) {
          QCOMPARE(snapshot.pixelColor(qRound(x * scale), top), ink);
          // At fractional scales the center stroke can occupy two device pixels.
          const int outside = top - qCeil(scale);
          QCOMPARE(snapshot.pixelColor(qRound(x * scale), outside), fill);
        }
      }
    }
    overlay.cancel();
  }

  void selectionActions_data() {
    QTest::addColumn<bool>("withEditor");
    QTest::addColumn<int>("key");
    QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
    QTest::addColumn<QString>("button");
    QTest::addColumn<RegionOverlay::Action>("action");
    using Action = RegionOverlay::Action;
    QTest::newRow("return") << true << int(Qt::Key_Return) << Qt::KeyboardModifiers{} << QString{} << Action::Copy;
    QTest::newRow("keypad-enter") << true << int(Qt::Key_Enter) << Qt::KeyboardModifiers(Qt::KeypadModifier)
                                  << QString{} << Action::Copy;
    QTest::newRow("shift-return") << true << int(Qt::Key_Return) << Qt::KeyboardModifiers(Qt::ShiftModifier)
                                  << QString{} << Action::OpenEditor;
    QTest::newRow("shift-keypad-enter") << true << int(Qt::Key_Enter) << (Qt::ShiftModifier | Qt::KeypadModifier)
                                        << QString{} << Action::OpenEditor;
    QTest::newRow("click-copy") << true << 0 << Qt::KeyboardModifiers{} << QStringLiteral("region-primary-action")
                                << Action::Copy;
    QTest::newRow("click-editor") << true << 0 << Qt::KeyboardModifiers{} << QStringLiteral("region-editor-action")
                                  << Action::OpenEditor;
    QTest::newRow("single-action") << false << int(Qt::Key_Return) << Qt::KeyboardModifiers{} << QString{}
                                   << Action::Select;
  }

  void selectionActions() {
    QFETCH(bool, withEditor);
    QFETCH(int, key);
    QFETCH(Qt::KeyboardModifiers, modifiers);
    QFETCH(QString, button);
    QFETCH(RegionOverlay::Action, action);

    QTemporaryDir fixtures;
    prepareFixtures(fixtures);
    if (QTest::currentTestFailed()) {
      return;
    }
    GrimAcquisition acquisition;
    QSignalSpy captured(&acquisition, &DesktopAcquisition::captured);
    acquisition.start(CursorPolicy::Exclude);
    QTRY_COMPARE(captured.size(), 1);

    auto* screen = QGuiApplication::primaryScreen();
    const QSize expected = screen->size();
    QImage image(expected, QImage::Format_RGB32);
    image.fill(Qt::blue);
    DesktopMapping mapping{
        {{screen->name(), QRectF(screen->geometry()), OutputTransform::Normal, 1, QRect(QPoint(), expected)}}, 1};
    const auto mode = withEditor ? RegionOverlay::Mode::SelectionWithEditor : RegionOverlay::Mode::SelectionOnly;
    RegionOverlay overlay(CaptureFrame(image, mapping), acquisition, mode);
    QSignalSpy selected(&overlay, &RegionOverlay::selected);
    overlay.openViews();
    QVERIFY(!overlay.surfaces_.empty());
    auto* view = overlay.surfaces_.front().view.get();
    view->resize(expected);
    QTRY_VERIFY(overlay.ready_);

    auto* hint = view->rootObject()->findChild<QQuickItem*>("region-selection-hint");
    QVERIFY(hint && hint->isVisible());
    const auto center = hint->mapToScene(hint->boundingRect().center()).toPoint();
    QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, center);
    QVERIFY(!hint->isVisible());
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, center);
    QVERIFY(hint->isVisible());

    const QPoint start(40, 50);
    const QPoint end(160, 130);
    QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(view, end);
    QTest::keyClick(view, Qt::Key_Return, Qt::ShiftModifier);
    QVERIFY(!overlay.pendingAction_);
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, end);

    QVERIFY(!hint->isVisible());
    for (const auto& point : {QPoint(100, 90), start}) {
      QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, point);
      QTest::mouseMove(view, point + QPoint(5, 5));
      QVERIFY(!hint->isVisible());
      QTest::mouseMove(view, point);
      QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point);
      QVERIFY(!hint->isVisible());
    }

    auto* preview = view->rootObject();
    auto* palette = preview->property("palette").value<QObject*>();
    QVERIFY(palette && palette->setProperty("accent", QColor(Qt::yellow)));
    auto* strip = preview->findChild<QQuickItem*>("region-selection-actions");
    auto* primary = preview->findChild<QQuickItem*>("region-primary-action");
    auto* editor = preview->findChild<QQuickItem*>("region-editor-action");
    auto* cancel = preview->findChild<QQuickItem*>("region-cancel-action");
    QVERIFY(strip && primary && editor && cancel);
    QVERIFY(strip->isVisible());
    QCOMPARE(editor->isVisible(), withEditor);
    QCOMPARE(primary->property("text").toString(), withEditor ? QStringLiteral("Copy") : QStringLiteral("Capture"));

    if (withEditor) {
      QCOMPARE(editor->property("keycap").toString(), QStringLiteral("Shift+Enter"));
      const qreal wideHeight = strip->height();
      preview->setWidth(180);
      QTRY_VERIFY(strip->height() > wideHeight);
      QVERIFY(strip->x() >= 0 && strip->x() + strip->width() <= preview->width());
      for (auto* item : {primary, editor, cancel}) {
        const auto topLeft = item->mapToItem(strip, QPointF{});
        QVERIFY(topLeft.x() >= 0 && topLeft.x() + item->width() <= strip->width());
        QVERIFY(topLeft.y() >= 0 && topLeft.y() + item->height() <= strip->height());
      }
      preview->setWidth(expected.width());
      QTRY_COMPARE(strip->height(), wideHeight);

      QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, start);
      QTest::keyClick(view, Qt::Key_Return);
      QTest::keyClick(view, Qt::Key_Return, Qt::ShiftModifier);
      QVERIFY(!overlay.pendingAction_);
      QVERIFY(!primary->isEnabled());
      QVERIFY(!editor->isEnabled());
      QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, start);
    } else {
      QTest::keyClick(view, Qt::Key_Return, Qt::ShiftModifier);
      QTest::keyClick(view, Qt::Key_Enter, Qt::ShiftModifier | Qt::KeypadModifier);
      QVERIFY(!overlay.pendingAction_);
    }

    // QTest processes events between key presses and releases. Keep the view alive
    // through duplicate input by holding only the confirmation query.
    overlay.layoutTimer_.stop();
    QTRY_VERIFY(overlay.layoutCheck_ == RegionOverlay::LayoutCheck::Idle);
    const auto hold = fixtures.filePath("hold-layout");
    QVERIFY(writeFixture(hold, {}));
    QSignalSpy verified(&acquisition, &GrimAcquisition::layoutVerified);
    if (key) {
      QTest::keyClick(view, static_cast<Qt::Key>(key), modifiers);
    } else {
      auto* item = preview->findChild<QQuickItem*>(button);
      QVERIFY(item);
      const auto center = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
      QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    }
    QVERIFY(overlay.pendingAction_ == action);
    QCOMPARE(selected.size(), 0);
    QVERIFY(!primary->isEnabled());
    QVERIFY(!editor->isEnabled());
    QTest::keyClick(view, Qt::Key_Return);
    QTest::keyClick(view, Qt::Key_Return, Qt::ShiftModifier);
    QVERIFY(overlay.pendingAction_ == action);
    QCOMPARE(overlay.layoutCheck_, RegionOverlay::LayoutCheck::Confirming);
    QCOMPARE(verified.size(), 0);
    QCOMPARE(selected.size(), 0);
    QVERIFY(QFile::remove(hold));
    QTRY_COMPARE(selected.size(), 1);
    QCOMPARE(verified.size(), 1);
    QCOMPARE(qvariant_cast<RegionOverlay::Action>(selected.front().at(0)), action);
    QCOMPARE(qvariant_cast<QImage>(selected.front().at(1)), image.copy(QRect(start, QSize(120, 80))));
  }

  void coverageRecovery_data() {
    QTest::addColumn<QString>("scenario");
    QTest::newRow("release-and-confirm") << QStringLiteral("recover");
    QTest::newRow("persistent-resize-events") << QStringLiteral("expire");
    QTest::newRow("verified-layout-change") << QStringLiteral("layout");
  }

  void coverageRecovery() {
    QFETCH(QString, scenario);
    QTemporaryDir fixtures;
    prepareFixtures(fixtures);
    if (QTest::currentTestFailed()) {
      return;
    }
    GrimAcquisition acquisition;
    QSignalSpy captured(&acquisition, &DesktopAcquisition::captured);
    acquisition.start(CursorPolicy::Exclude);
    QTRY_COMPARE(captured.size(), 1);

    auto* screen = QGuiApplication::primaryScreen();
    const QSize expected = screen->size();
    QImage image(expected, QImage::Format_RGB32);
    image.fill(Qt::blue);
    image.setPixelColor(40, 50, Qt::red);
    DesktopMapping mapping{
        {{screen->name(), QRectF(screen->geometry()), OutputTransform::Normal, 1, QRect(QPoint(), expected)}}, 1};
    RegionOverlay overlay(CaptureFrame(image, mapping), acquisition, RegionOverlay::Mode::SelectionOnly);
    QSignalSpy selected(&overlay, &RegionOverlay::selected);
    QSignalSpy failed(&overlay, &RegionOverlay::failed);
    QSignalSpy verified(&acquisition, &GrimAcquisition::layoutVerified);
    overlay.openViews();
    QVERIFY(!overlay.surfaces_.empty());
    auto* view = overlay.surfaces_.front().view.get();
    QVERIFY(view);
    view->resize(expected);
    QTRY_VERIFY(overlay.ready_);

    const QPoint start(40, 50);
    const QPoint end(160, 130);
    QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, start);
    QVERIFY(overlay.dragView_);
    view->resize(expected - QSize(1, 0));
    QTRY_VERIFY(overlay.recoveryTimer_.isActive());
    QTest::mouseMove(view, end - QPoint(10, 10));
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, end);
    QVERIFY(!overlay.dragView_);
    QTest::keyClick(view, Qt::Key_Return);
    QVERIFY(overlay.pendingAction_ == RegionOverlay::Action::Select);
    QCOMPARE(selected.size(), 0);
    QVERIFY(overlay.layoutCheck_ != RegionOverlay::LayoutCheck::Confirming);

    if (scenario == QStringLiteral("recover")) {
      view->resize(expected);
      QTRY_COMPARE(selected.size(), 1);
      QVERIFY(!verified.isEmpty());
      const auto crop = qvariant_cast<QImage>(selected.front().at(1));
      QCOMPARE(crop, image.copy(QRect(start, QSize(120, 80))));
      QCOMPARE(failed.size(), 0);
    } else if (scenario == QStringLiteral("expire")) {
      const auto deadline = overlay.recoveryTimer_.id();
      for (int widthChange : {2, 3, 4}) {
        view->resize(expected - QSize(widthChange, 0));
        QCoreApplication::processEvents();
        QCOMPARE(overlay.recoveryTimer_.id(), deadline);
      }
      QTRY_COMPARE(failed.size(), 1);
      QVERIFY(failed.front().front().toString().contains(QStringLiteral("changed size")));
      QCOMPARE(selected.size(), 0);
    } else {
      QByteArray changed(monitor);
      changed.replace("\"x\":0", "\"x\":1");
      QVERIFY(writeFixture(fixtures.filePath("layout.json"), changed));
      // Run the regular poll while the overlay is still recovering.
      QVERIFY(QMetaObject::invokeMethod(&overlay.layoutTimer_, "timeout"));
      QTRY_COMPARE(failed.size(), 1);
      QCOMPARE(failed.front().front().toString(), QStringLiteral("Monitor layout changed during region selection."));
      QCOMPARE(selected.size(), 0);
    }
  }
};

}  // namespace screenshot

QTEST_MAIN(screenshot::RegionOverlayTest)
#include "region_overlay_test.moc"
