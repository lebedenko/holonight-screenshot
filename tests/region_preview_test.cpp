#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTest>

#include <memory>

class FrozenOutputStub : public QQuickItem {
  Q_OBJECT

 signals:
  void desktopRequested(bool desktop);
  void copyRequested();
  void saveRequested();
  void cancelRequested();
  void toolRequested(int tool);
  void colorRequested(const QColor& color);
  void undoRequested();
};

class RegionPreviewTest final : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase() { qmlRegisterType<FrozenOutputStub>("Holonight.Screenshot", 1, 0, "FrozenOutput"); }

  void selectionActions_data() {
    QTest::addColumn<QRectF>("crop");
    QTest::addColumn<int>("placement");
    QTest::addColumn<int>("surfaceHeight");
    QTest::newRow("below small crop") << QRectF(305, 200, 30, 21) << 1 << 480;
    QTest::newRow("above bottom edge") << QRectF(305, 459, 30, 21) << -1 << 480;
    QTest::newRow("inside tall crop") << QRectF(20, 12, 400, 456) << 0 << 480;
    QTest::newRow("inside with badge collision") << QRectF(20, 12, 400, 50) << 0 << 90;
  }

  void selectionActions() {
    QFETCH(QRectF, crop);
    QFETCH(int, placement);
    QFETCH(int, surfaceHeight);
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/RegionPreview.qml"));
    std::unique_ptr<QObject> preview(component.createWithInitialProperties({{"width", 640},
                                                                            {"height", surfaceHeight},
                                                                            {"selectionOnly", true},
                                                                            {"hasCrop", true},
                                                                            {"visibleCrop", crop},
                                                                            {"badgePixels", crop.size()}}));
    QVERIFY2(preview, qPrintable(component.errorString()));
    auto* strip = preview->findChild<QQuickItem*>("region-selection-actions");
    auto* badge = preview->findChild<QQuickItem*>("region-dimensions");
    QVERIFY(strip && strip->isVisible() && strip->width() > 0 && strip->height() > 0);
    QVERIFY(badge && badge->isVisible() && badge->width() > 0 && badge->height() > 0);
    const QRectF stripBounds(strip->position(), strip->size());
    const QRectF badgeBounds(badge->position(), badge->size());
    const QRectF surface(0, 0, 640, surfaceHeight);
    QVERIFY(surface.contains(stripBounds));
    QVERIFY(surface.contains(badgeBounds));
    QVERIFY(!stripBounds.intersects(badgeBounds));
    QCOMPARE(stripBounds.center().x(), crop.center().x());

    if (placement > 0) {
      QVERIFY(stripBounds.top() > crop.bottom() + 10);
    } else if (placement < 0) {
      QVERIFY(stripBounds.bottom() < crop.top() - 10);
    } else {
      QVERIFY(crop.contains(stripBounds));
      QVERIFY(crop.bottom() - stripBounds.bottom() <= 10);
    }
  }
};

QTEST_MAIN(RegionPreviewTest)
#include "region_preview_test.moc"
