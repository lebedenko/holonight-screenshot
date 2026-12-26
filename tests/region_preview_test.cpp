#include <QFile>
#include <QLibraryInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cmath>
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

  void standalonePalette() {
    // Restrict imports even on a developer machine with Holonight.Core installed.
    QTemporaryDir imports;
    QVERIFY(imports.isValid());
    for (const auto* module : {"QtQuick", "QtQml", "Qt"}) {
      const auto path = QLibraryInfo::path(QLibraryInfo::QmlImportsPath) + "/" + module;
      if (QFile::exists(path)) {
        QVERIFY(QFile::link(path, imports.filePath(module)));
      }
    }
    QQmlEngine engine;
    engine.setImportPathList({imports.path(), "qrc:/qt/qml"});
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/RegionPreview.qml"));
    std::unique_ptr<QObject> preview(component.createWithInitialProperties({{"width", 640},
                                                                            {"height", 480},
                                                                            {"pointPicker", true},
                                                                            {"pickerActive", true},
                                                                            {"pickerPoint", QPointF(22, 44)},
                                                                            {"pickerColor", QColor(Qt::green)}}));
    QVERIFY2(preview, qPrintable(component.errorString()));
    auto* palette = preview->property("palette").value<QObject*>();
    auto* card = preview->findChild<QQuickItem*>("color-picker-card");
    auto* label = preview->findChild<QQuickItem*>("color-picker-hex");
    QVERIFY(palette && card && label);
    const QList<QColor> pixels{Qt::red, Qt::green, Qt::blue};
    QVERIFY(preview->setProperty("pickerPixels", QVariant::fromValue(pixels)));
    const auto position = card->position();
    for (const bool dark : {false, true}) {
      const QColor fill(dark ? Qt::black : Qt::white);
      const QColor ink(dark ? Qt::white : Qt::black);
      QVERIFY(palette->setProperty("window", fill));
      QVERIFY(palette->setProperty("windowText", ink));
      QVERIFY(palette->setProperty("accent", fill));
      QVERIFY(palette->setProperty("highlight", QColor(Qt::magenta)));
      QCOMPARE(card->property("color").value<QColor>(), fill);
      QCOMPARE(label->property("color").value<QColor>(), ink);
      QCOMPARE(preview->property("selectionAccent").value<QColor>(), fill);
      QCOMPARE(preview->property("selectionEdge").value<QColor>(), ink);
      QCOMPARE(card->position(), position);
      QCOMPARE(preview->property("pickerPixels").value<QList<QColor>>(), pixels);
      QCOMPARE(label->property("text").toString(), "#00FF00");
      QCOMPARE(preview->property("pickerPoint").toPointF(), QPointF(22, 44));
    }
    const QColor transparent(12, 34, 56, 0);
    QVERIFY(palette->setProperty("window", transparent));
    QVERIFY(palette->setProperty("accent", transparent));
    QCOMPARE(card->property("color").value<QColor>(), transparent);
    QCOMPARE(preview->property("selectionAccent").value<QColor>(), transparent);
  }

  void selectedTextContrast() {
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/RegionPreview.qml"));
    std::unique_ptr<QObject> preview(component.createWithInitialProperties(
        {{"width", 640}, {"height", 480}, {"primaryOutput", true}, {"portalMode", true}, {"targetChoice", true}}));
    QVERIFY2(preview, qPrintable(component.errorString()));
    auto* area = preview->findChild<QQuickItem*>("region-area-action");
    QVERIFY(area && area->isVisible() && area->property("highlighted").toBool());
    auto* resolver = area->property("controlColors").value<QObject*>();
    if (!resolver) {
      QSKIP("The active Qt style owns its selected button treatment");
    }
    const auto colors = resolver->property("colors").toMap();
    const auto luminance = [](QColor color) {
      const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
      return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    };
    auto* content = area->property("contentItem").value<QQuickItem*>();
    QVERIFY(content);
    const auto ink = content->property("color").value<QColor>();
    QCOMPARE(ink, colors.value("onPrimary").value<QColor>());
    for (const auto* role : {"primary", "primaryHover", "primaryPressed"}) {
      const auto fill = colors.value(role).value<QColor>();
      QVERIFY(fill.isValid() && fill.alpha() == 255);
      const auto a = luminance(ink);
      const auto b = luminance(fill);
      QVERIFY2((std::max(a, b) + 0.05) / (std::min(a, b) + 0.05) >= 4.5, role);
    }
  }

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

  void colorCardFollowsPointerAndFormatsSample_data() {
    QTest::addColumn<QColor>("sample");
    QTest::addColumn<QString>("hex");
    QTest::addColumn<QString>("rgb");
    QTest::newRow("black") << QColor(Qt::black) << "#000000" << "RGB 0, 0, 0";
    QTest::newRow("white") << QColor(Qt::white) << "#FFFFFF" << "RGB 255, 255, 255";
    QTest::newRow("mixed") << QColor(88, 164, 255) << "#58A4FF" << "RGB 88, 164, 255";
    QTest::newRow("rounding") << QColor::fromRgba64(32767, 32768, 129, 65535) << "#7F8001" << "RGB 127, 128, 1";
  }

  void colorCardFollowsPointerAndFormatsSample() {
    QFETCH(QColor, sample);
    QFETCH(QString, hex);
    QFETCH(QString, rgb);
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
    QVERIFY(preview->setProperty("pickerColor", sample));
    QVERIFY(preview->setProperty("pickerPixels", QVariant::fromValue(QList{QColor(Qt::red)})));
    QVERIFY(preview->setProperty("pickerPoint", QPointF(1, 1)));
    QVERIFY(preview->setProperty("pickerActive", true));
    QVERIFY(card->isVisible());
    QVERIFY(card->x() > 1 && card->y() > 1);
    QCOMPARE(preview->findChild<QQuickItem*>("color-picker-hex")->property("text").toString(), hex);
    QCOMPARE(preview->findChild<QQuickItem*>("color-picker-rgb")->property("text").toString(), rgb);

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
