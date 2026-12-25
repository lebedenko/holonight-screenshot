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
  void editorRequested();
  void cancelRequested();
  void toolRequested(int tool);
  void colorRequested(const QColor& color);
  void undoRequested();
};

class RegionPreviewTest final : public QObject {
  Q_OBJECT

 private slots:
  void initTestCase() { qmlRegisterType<FrozenOutputStub>("Holonight.Screenshot", 1, 0, "FrozenOutput"); }

  void selectionHint() {
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/RegionPreview.qml"));
    std::unique_ptr<QObject> preview(component.createWithInitialProperties({{"width", 640}, {"height", 480}}));
    QVERIFY2(preview, qPrintable(component.errorString()));
    auto* hint = preview->findChild<QQuickItem*>("region-selection-hint");
    QVERIFY(hint && hint->isVisible());
    QVERIFY(!hint->isEnabled());
    QVERIFY(!hint->activeFocusOnTab());
    const auto height = hint->height();
    preview->setProperty("width", 180);
    QTRY_VERIFY(hint->height() > height);
    QVERIFY(hint->width() <= 180);
    QVERIFY(qAbs(hint->x() + hint->width() / 2 - 90) <= 0.5);
    for (const auto* mode : {"portalMode", "desktop", "pointPicker"}) {
      QVERIFY(preview->setProperty(mode, true));
      QVERIFY(!hint->isVisible());
      QVERIFY(preview->setProperty(mode, false));
      QVERIFY(hint->isVisible());
    }
    auto* palette = hint->property("palette").value<QObject*>();
    auto* background = hint->property("background").value<QQuickItem*>();
    QVERIFY(palette && background);
    QVERIFY(palette->setProperty("toolTipBase", QColor(Qt::black)));
    QVERIFY(palette->setProperty("toolTipText", QColor(Qt::white)));
    QCOMPARE(background->property("color").value<QColor>(), QColor(Qt::black));
    QCOMPARE(hint->property("color").value<QColor>(), QColor(Qt::white));
  }

  void colorCardFollowsPointerAndFormatsSample() {
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/RegionPreview.qml"));
    std::unique_ptr<QObject> preview(component.createWithInitialProperties(
        {{"width", 640}, {"height", 480}, {"pointPicker", true}, {"portalMode", true}, {"primaryOutput", true}}));
    QVERIFY2(preview, qPrintable(component.errorString()));
    auto* card = preview->findChild<QQuickItem*>("color-picker-card");
    auto* actions = preview->property("actionBar").value<QQuickItem*>();
    QVERIFY(card && !card->isVisible());
    QVERIFY(actions && actions->isVisible());
    const auto actionPosition = actions->position();
    QVERIFY(preview->setProperty("pickerColor", QColor(0x58, 0xa4, 0xff)));
    QVERIFY(preview->setProperty("pickerPixels", QVariant::fromValue(QList{QColor(Qt::red)})));
    QVERIFY(preview->setProperty("pickerPoint", QPointF(1, 1)));
    QVERIFY(preview->setProperty("pickerActive", true));
    QVERIFY(card->isVisible());
    QVERIFY(card->x() > 1 && card->y() > 1);
    QCOMPARE(preview->findChild<QQuickItem*>("color-picker-hex")->property("text").toString(), "#58A4FF");
    QCOMPARE(preview->findChild<QQuickItem*>("color-picker-rgb")->property("text").toString(),
             "RGB 0.345, 0.643, 1.000");

    QVERIFY(preview->setProperty("pickerPoint", QPointF(639, 479)));
    QVERIFY(QRectF(0, 0, 640, 480).contains(QRectF(card->position(), card->size())));
    QVERIFY(card->x() + card->width() < 639);
    QVERIFY(card->y() + card->height() < 479);
    QCOMPARE(actions->position(), actionPosition);
  }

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
