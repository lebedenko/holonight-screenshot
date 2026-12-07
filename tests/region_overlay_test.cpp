#include "region_overlay.h"

#include "grim_acquisition.h"

#include <QFile>
#include <QGuiApplication>
#include <QQuickView>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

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

 private slots:
  void coverageRecovery_data() {
    QTest::addColumn<QString>("scenario");
    QTest::newRow("release-and-confirm") << QStringLiteral("recover");
    QTest::newRow("persistent-resize-events") << QStringLiteral("expire");
    QTest::newRow("verified-layout-change") << QStringLiteral("layout");
  }

  void coverageRecovery() {
    QFETCH(QString, scenario);
    QTemporaryDir fixtures;
    QVERIFY(fixtures.isValid());
    QVERIFY(writeFixture(fixtures.filePath("layout.json"), monitor));
    QVERIFY(writeFixture(fixtures.filePath("hyprctl"), "#!/bin/sh\nexec /bin/cat \"${0%/*}/layout.json\"\n"));
    QVERIFY(writeFixture(fixtures.filePath("grim"), "#!/bin/sh\nexec /bin/cat \"${0%/*}/frame.png\"\n"));
    QImage fixture(8, 8, QImage::Format_RGB32);
    fixture.fill(Qt::blue);
    QVERIFY(fixture.save(fixtures.filePath("frame.png")));
    qputenv("PATH", QFile::encodeName(fixtures.path()));
    qputenv("XDG_CURRENT_DESKTOP", "Hyprland");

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
