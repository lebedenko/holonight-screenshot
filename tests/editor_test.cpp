#include "editor_document.h"

#include <QColorSpace>
#include <QTest>

using screenshot::EditorDocument;

namespace {

void draw(EditorDocument& document, EditorDocument::Tool tool, QPointF start, QPointF end, QColor color = Qt::red) {
  document.setTool(tool);
  document.setPropertyValue("color", color);
  document.begin(start, 1);
  document.finish(end);
}

class EditorTest final : public QObject {
  Q_OBJECT

 private slots:
  void exportedStateSurvivesHistoryChanges() {
    EditorDocument document;
    document.reset(QImage(100, 100, QImage::Format_RGB32));
    draw(document, EditorDocument::Pen, {10, 10}, {20, 20});
    const auto exported = document.stateId();
    draw(document, EditorDocument::Pen, {30, 30}, {40, 40});
    document.markClean(exported);
    QVERIFY(document.dirty());
    document.undo();
    QVERIFY(!document.dirty());
    document.redo();
    QVERIFY(document.dirty());
    document.undo();
    document.undo();
    draw(document, EditorDocument::Pen, {50, 50}, {60, 60});
    QVERIFY(document.dirty());
    QVERIFY(!document.canRedo());
  }

  void cleanBaselineFollowsHistory() {
    EditorDocument document;
    document.reset(QImage(100, 100, QImage::Format_RGB32));
    document.setTool(EditorDocument::Pen);
    document.setPropertyValue("width", 12);
    QVERIFY(!document.dirty());
    document.begin({10, 10}, 1);
    QVERIFY(document.busy());
    QVERIFY(!document.dirty());
    document.cancelGesture();
    QVERIFY(!document.dirty());

    draw(document, EditorDocument::Pen, {10, 10}, {20, 20});
    QVERIFY(document.dirty());
    document.undo();
    QVERIFY(!document.dirty());
    document.redo();
    QVERIFY(document.dirty());
    document.markClean(document.stateId());
    QVERIFY(!document.dirty());
    document.undo();
    QVERIFY(document.dirty());
    document.redo();
    QVERIFY(!document.dirty());
    document.undo();
    draw(document, EditorDocument::Pen, {30, 30}, {40, 40});
    QVERIFY(document.dirty());
    QVERIFY(!document.canRedo());
    document.reset({});
    QVERIFY(!document.dirty());
  }

  void fontEditUpdatesRenderingInOneHistoryStep_data() {
    QTest::addColumn<int>("tool");
    QTest::newRow("text") << int(EditorDocument::Text);
    QTest::newRow("annotation box") << int(EditorDocument::AnnotationBox);
    QTest::newRow("number") << int(EditorDocument::Number);
  }

  void fontEditUpdatesRenderingInOneHistoryStep() {
    QFETCH(int, tool);
    QImage fixture(500, 400, QImage::Format_ARGB32_Premultiplied);
    fixture.fill(Qt::black);
    EditorDocument document;
    document.reset(fixture);
    const QPointF origin(150, 220);
    const QPointF end(260, 100);
    const auto kind = static_cast<EditorDocument::Tool>(tool);
    draw(document, kind, origin, end);
    if (document.editingText()) {
      document.commitText("Sample label");
    }
    const auto original = document.render();
    document.setTool(EditorDocument::Select);
    const auto hit = kind == EditorDocument::AnnotationBox ? end : origin;
    document.begin(hit, 1);
    document.finish(hit);
    QCOMPARE(document.propertyTool(), tool);
    const auto before = document.properties();
    const auto geometry = document.selection();
    const auto unchanged = document.revision();
    document.setFontProperties(before.value("family").toString(), before.value("weight").toInt(),
                               before.value("italic").toBool(), before.value("size").toInt());
    QCOMPARE(document.revision(), unchanged);

    const QString missingFamily("Missing font picker test family");
    document.setFontProperties(missingFamily, 650, true, 42);
    const auto after = document.properties();
    QCOMPARE(after.value("family").toString(), missingFamily);
    QCOMPARE(after.value("weight").toInt(), 650);
    QCOMPARE(after.value("italic").toBool(), true);
    QCOMPARE(after.value("size").toInt(), kind == EditorDocument::Number ? before.value("size").toInt() : 42);
    if (kind == EditorDocument::AnnotationBox) {
      QCOMPARE(document.selectionEndpoints(), QVariantList{origin});
      QCOMPARE(document.selection().center(), geometry.center());
      QVERIFY(document.selection().height() > geometry.height());
    } else {
      QCOMPARE(document.selection(), geometry);
    }
    const auto updated = document.render();
    QVERIFY(updated != original);
    document.undo();
    QCOMPARE(document.render(), original);
    document.redo();
    QCOMPARE(document.render(), updated);
    document.undo();
    document.undo();
    QVERIFY(!document.canUndo());
    QCOMPARE(document.render(), fixture);
  }

  void calloutClickPlacementAndDraft() {
    QImage original(340, 300, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    document.startCrop();
    document.begin({20, 30}, 0);
    document.finish({320, 280});
    document.applyCrop();
    const QRectF crop(document.crop());
    const auto unmarked = document.render();
    document.setTool(EditorDocument::AnnotationBox);

    document.begin({23, 120}, 6);
    document.finish({26, 120});
    const auto above = document.textBox();
    QCOMPARE(above.left(), crop.left());
    QCOMPARE(above.bottom(), 80.0);
    QVERIFY(crop.contains(above));
    QVERIFY(document.render(true) != unmarked);
    QCOMPARE(document.render(), unmarked);
    document.cancelText();

    document.begin({317, 32}, 6);
    document.finish({317, 32});
    const auto below = document.textBox();
    QCOMPARE(below.right(), crop.right());
    QCOMPARE(below.top(), 72.0);
    document.updateCalloutText(QString(80, u'W'));
    const auto wrapped = document.textBox();
    QCOMPARE(wrapped.width(), 240.0);
    QVERIFY(wrapped.height() > below.height());
    QVERIFY(crop.contains(wrapped));
    QVERIFY(!wrapped.contains(QPointF(317, 32)));
    document.commitText("   ");
    QVERIFY(!document.editingText());
    QCOMPARE(document.render(), unmarked);
    QVERIFY(!document.canRedo());
    document.undo();
    QCOMPARE(document.crop(), original.rect());
  }

  void editTextHitTestingAndHistory() {
    EditorDocument document;
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::black);
    document.reset(image);
    const QPointF center(120, 90);
    QVERIFY(!document.editTextAt(center));
    for (const auto& text : {"under", "over"}) {
      draw(document, EditorDocument::Text, {40, 40}, {220, 140});
      QVERIFY(!document.editTextAt(center));
      document.commitText(text);
    }
    QVERIFY(!document.editTextAt(center));
    document.setTool(EditorDocument::Select);
    document.begin(center, 1);
    document.finish(center);
    const auto box = document.selection();
    const auto original = document.stateId();
    QVERIFY(!document.editTextAt({221, 90}));
    document.beginTextResize(box.bottomRight(), Qt::BottomEdge | Qt::RightEdge);
    QVERIFY(!document.editTextAt(box.bottomRight()));
    QVERIFY(document.busy());
    document.cancelGesture();
    QVERIFY(document.editTextAt(center));
    QVERIFY(document.hasSelection());
    QVERIFY(document.selection().isEmpty());
    QCOMPARE(document.draftText(), QString("over"));
    QVERIFY(!document.editTextAt(center));
    document.cancelText();
    QVERIFY(document.editTextAt(center));
    document.commitText("over");
    QCOMPARE(document.stateId(), original);
    document.begin(center, 1);
    QVERIFY(document.editTextAt(center));
    document.commitText("changed");
    QCOMPARE(document.selection(), box);
    const auto edited = document.stateId();
    QVERIFY(edited != original);
    document.undo();
    QCOMPARE(document.stateId(), original);
    document.redo();
    QCOMPARE(document.stateId(), edited);

    draw(document, EditorDocument::Line, {40, 90}, {220, 90});
    document.setTool(EditorDocument::Select);
    document.begin(center, 1);
    document.finish(center);
    QCOMPARE(document.propertyTool(), EditorDocument::Line);
    QVERIFY(!document.editTextAt(center));
    document.startCrop();
    QVERIFY(!document.editTextAt(center));
  }

  void calloutMovementAndHistory() {
    QImage original(420, 380, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);

    const QPointF target(150, 220);
    const QPointF above(150, 100);
    draw(document, EditorDocument::AnnotationBox, target, above);
    document.commitText("Selected project");
    const auto committed = document.render();
    QVERIFY(committed != original);
    QCOMPARE(document.tool(), EditorDocument::AnnotationBox);

    const QPointF lowerTarget(305, 140);
    const QPointF below(290, 260);
    document.begin(lowerTarget, 6);
    document.move(below);
    QVERIFY(document.render(true) != committed);
    QCOMPARE(document.render(), committed);
    document.finish(below);
    document.updateCalloutText("Open project\nin terminal");
    QCOMPARE(document.textBox().center(), below);
    document.cancelText();
    QCOMPARE(document.render(), committed);

    document.setTool(EditorDocument::Select);
    const QPointF bend(143, 170);
    QVERIFY(committed.pixelColor(bend.toPoint()) != QColor(Qt::black));
    document.begin(bend, 0);
    document.finish(bend);
    QCOMPARE(document.propertyTool(), EditorDocument::AnnotationBox);
    QVERIFY(!document.editTextAt(bend));
    QVERIFY(!document.editTextAt(target));
    QCOMPARE(document.selection().center(), above);
    QCOMPARE(document.selectionEndpoints(), QVariantList{target});
    document.begin({150, 170}, 0);
    document.finish({150, 170});
    QCOMPARE(document.propertyTool(), EditorDocument::Select);

    document.begin(above, 0);
    const QPointF movedCenter(180, 110);
    document.finish(movedCenter);
    QCOMPARE(document.selection().center(), movedCenter);
    QCOMPARE(document.selectionEndpoints(), QVariantList{target});
    const auto moved = document.render();
    document.beginAnnotationResize(target, 0, 0);
    const QPointF newTarget(210, 230);
    document.finish(newTarget);
    QCOMPARE(document.selectionEndpoints(), QVariantList{newTarget});
    QCOMPARE(document.selection().center(), movedCenter);
    const auto retargeted = document.render();

    QVERIFY(document.editTextAt(movedCenter));
    document.updateCalloutText("Renamed");
    QCOMPARE(document.render(), retargeted);
    document.commitText("Renamed");
    const auto edited = document.render();
    QVERIFY(edited != retargeted);
    document.deleteSelection();
    QCOMPARE(document.render(), original);
    document.undo();
    QCOMPARE(document.render(), edited);
    document.undo();
    QCOMPARE(document.render(), retargeted);
    document.undo();
    QCOMPARE(document.render(), moved);
    document.undo();
    QCOMPARE(document.render(), committed);
    document.redo();
    QCOMPARE(document.render(), moved);
    document.redo();
    QCOMPARE(document.render(), retargeted);
    document.redo();
    QCOMPARE(document.render(), edited);
    document.redo();
    QCOMPARE(document.render(), original);
  }

  void selectionPropertiesAndHistory() {
    QImage original(80, 60, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    draw(document, EditorDocument::Rectangle, {5, 5}, {50, 45});
    draw(document, EditorDocument::Ellipse, {10, 10}, {40, 35}, Qt::yellow);

    document.setTool(EditorDocument::Select);
    document.begin({22, 20}, 1);
    document.finish({22, 20});
    QCOMPARE(document.propertyTool(), EditorDocument::Ellipse);
    document.setPropertyValue("fill", QColor(Qt::green));
    QCOMPARE(document.render().pixelColor(22, 20), QColor(Qt::green));

    document.begin({22, 20}, 1);
    document.finish({52, 30});
    QCOMPARE(document.render().pixelColor(22, 20), QColor(Qt::black));
    QCOMPARE(document.render().pixelColor(52, 30), QColor(Qt::green));
    document.deleteSelection();
    QCOMPARE(document.render().pixelColor(52, 30), QColor(Qt::black));
    document.undo();
    QCOMPARE(document.render().pixelColor(52, 30), QColor(Qt::green));
    document.undo();
    QCOMPARE(document.render().pixelColor(22, 20), QColor(Qt::green));
    document.undo();
    QCOMPARE(document.render().pixelColor(22, 20), QColor(Qt::black));
    document.redo();
    QCOMPARE(document.render().pixelColor(22, 20), QColor(Qt::green));
  }

  void linePreviewSelectionAndHistory() {
    QImage original(80, 60, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    document.setTool(EditorDocument::Line);
    document.setPropertyValue("color", QColor(Qt::red));
    document.setPropertyValue("width", 6);
    document.begin({50, 20}, 1);
    document.finish({50, 20});
    QVERIFY(!document.canUndo());

    document.begin({50, 20}, 1);
    document.move({30, 35});
    document.move({10, 20});
    QCOMPARE(document.render(true).pixelColor(30, 20), QColor(Qt::red));
    QCOMPARE(document.render(true).pixelColor(30, 35), QColor(Qt::black));
    QCOMPARE(document.render(), original);
    document.finish({10, 20});
    const auto committed = document.render();
    QCOMPARE(committed.pixelColor(30, 22), QColor(Qt::red));
    QCOMPARE(committed.pixelColor(30, 28), QColor(Qt::black));
    document.undo();
    QCOMPARE(document.render(), original);
    document.redo();
    QCOMPARE(document.render(), committed);

    document.setTool(EditorDocument::Select);
    document.begin({30, 20}, 1);
    document.finish({30, 30});
    QCOMPARE(document.propertyTool(), EditorDocument::Line);
    QVERIFY(!document.selection().isEmpty());
    document.setPropertyValue("color", QColor(Qt::green));
    QCOMPARE(document.render().pixelColor(30, 20), QColor(Qt::black));
    QCOMPARE(document.render().pixelColor(30, 30), QColor(Qt::green));
    document.deleteSelection();
    QCOMPARE(document.render(), original);
  }

  void shapeDragGeometry_data() {
    QTest::addColumn<int>("tool");
    QTest::addColumn<QPointF>("start");
    QTest::addColumn<QPointF>("end");
    QTest::addColumn<bool>("constrain");
    QTest::addColumn<bool>("crop");
    QTest::addColumn<QPointF>("expectedEnd");

    for (const auto tool : {EditorDocument::Rectangle, EditorDocument::Ellipse}) {
      const QByteArray prefix = tool == EditorDocument::Rectangle ? "rectangle-" : "ellipse-";
      const auto row = [&](const char* name, QPointF start, QPointF end, bool constrain, bool crop,
                           QPointF expectedEnd) {
        QTest::newRow(prefix + name) << int(tool) << start << end << constrain << crop << expectedEnd;
      };
      row("ordinary", {20, 20}, {50, 30}, false, false, {50, 30});
      row("reverse", {55, 45}, {40, 15}, true, false, {25, 15});
      row("horizontal", {50, 20}, {30, 20}, true, false, {30, 40});
      row("vertical", {20, 45}, {20, 30}, true, false, {35, 30});
      row("bottom-edge", {20, 60}, {45, 60}, true, false, {45, 35});
      row("right-edge", {80, 10}, {80, 35}, true, false, {55, 35});
      row("image-bound", {55, 45}, {100, 50}, true, false, {70, 60});
      row("crop-bound", {50, 35}, {100, 38}, true, true, {60, 45});
      row("click", {20, 20}, {20, 20}, true, false, {20, 20});
    }
  }

  void shapeDragGeometry() {
    QFETCH(int, tool);
    QFETCH(QPointF, start);
    QFETCH(QPointF, end);
    QFETCH(bool, constrain);
    QFETCH(bool, crop);
    QFETCH(QPointF, expectedEnd);

    QImage original(80, 60, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    EditorDocument expected;
    for (auto* editor : {&document, &expected}) {
      editor->reset(original);
      if (crop) {
        editor->startCrop();
        editor->begin({10, 10}, 1);
        editor->finish({65, 45});
        editor->applyCrop();
      }
      editor->setTool(tool);
    }

    const auto before = document.render();
    expected.begin(start, 1);
    expected.finish(expectedEnd);
    const auto committed = expected.render();
    document.begin(start, 1);
    document.move(end, constrain);
    QCOMPARE(document.render(true), committed);
    QCOMPARE(document.render(), before);
    document.finish(end, constrain);
    QCOMPARE(document.render(), committed);

    if (start == end) {
      QCOMPARE(committed, before);
      QVERIFY(!document.canUndo());
    } else {
      QVERIFY(committed != before);
      QVERIFY(document.canUndo());
      document.undo();
      QCOMPARE(document.render(), before);
      QVERIFY(document.canRedo());
      document.redo();
      QCOMPARE(document.render(), committed);
    }
  }

  void selectionAndPendingCropPreserveTranslucentPixels() {
    EditorDocument document;
    QImage image(100, 100, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    document.reset(image);
    document.setTool(EditorDocument::Rectangle);
    const QColor fill(255, 255, 0, 128);
    document.setPropertyValue("fill", fill);
    draw(document, EditorDocument::Rectangle, {10, 10}, {90, 90});
    const auto exported = document.render();
    QCOMPARE(exported.pixelColor(50, 50), fill);
    document.setTool(EditorDocument::Select);
    document.begin({50, 50}, 1);
    document.finish({50, 50});
    QVERIFY(!document.selectionBox().isEmpty());
    QCOMPARE(document.render(), exported);
    QCOMPARE(document.render(true), exported);
    document.startCrop();
    document.begin({25, 25}, 1);
    document.finish({75, 75});
    QCOMPARE(document.pendingCrop(), QRectF(25, 25, 50, 50));
    QCOMPARE(document.render(), exported);
    QCOMPARE(document.render(true), exported);
    document.cancelCrop();
    QCOMPARE(document.render(), exported);
  }

  void cropBoundsAndRendering() {
    QImage original(50, 40, QImage::Format_RGB32);
    original.setColorSpace(QColorSpace::DisplayP3);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    draw(document, EditorDocument::Rectangle, {14, 12}, {36, 32});
    const auto full = document.render();
    document.startCrop();
    document.begin({10, 8}, 1);
    document.finish({60, 70});
    QCOMPARE(document.pendingCrop(), QRectF(10, 8, 40, 32));
    document.begin({10, 8}, 1);
    document.finish({12, 10});
    QCOMPARE(document.pendingCrop(), QRectF(12, 10, 38, 30));
    document.begin({20, 20}, 1);
    document.finish({18, 17});
    QCOMPARE(document.pendingCrop(), QRectF(10, 7, 38, 30));
    QVERIFY(document.busy());
    QCOMPARE(document.render(), full);
    document.applyCrop();
    QCOMPARE(document.render(), full.copy(10, 7, 38, 30));
    QCOMPARE(document.render().colorSpace(), original.colorSpace());
    QCOMPARE(document.render(true), document.render().convertedToColorSpace(QColorSpace::SRgb));
    document.undo();
    QCOMPARE(document.render(), full);
    document.redo();
    QCOMPARE(document.crop(), QRect(10, 7, 38, 30));
    document.startCrop();
    document.begin({1, 1}, 1);
    document.finish({6, 6});
    document.cancelCrop();
    QCOMPARE(document.crop(), QRect(10, 7, 38, 30));
  }

  void blurUsesPrecedingMarks() {
    QImage original(40, 40, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    draw(document, EditorDocument::Pen, {8, 5}, {8, 34});
    draw(document, EditorDocument::Blur, {2, 2}, {38, 38});
    draw(document, EditorDocument::Pen, {24, 5}, {24, 34}, Qt::green);
    const auto result = document.render();
    QVERIFY(result.pixelColor(8, 20).red() < 255);
    QVERIFY(result.pixelColor(12, 20).red() > 0);
    QCOMPARE(result.pixelColor(24, 20), QColor(Qt::green));
    QCOMPARE(document.render(true), result);
  }

  void redactionMasksSourceBeforeBlurAndCoversLaterMarks() {
    const QRect mask(10, 12, 15, 15);
    const auto setup = [&](EditorDocument& document, QColor privateColor) {
      QImage source(48, 40, QImage::Format_ARGB32);
      source.fill(Qt::white);
      for (int y = mask.top(); y <= mask.bottom(); ++y) {
        for (int x = mask.left(); x <= mask.right(); ++x) {
          source.setPixelColor(x, y, privateColor);
        }
      }
      EditorDocument::ToolDefaults saved;
      saved[EditorDocument::Blur]["strength"] = 7;
      document.reset(source, {}, saved);
      draw(document, EditorDocument::Blur, {4, 8}, {20, 30});
      document.setPropertyValue("redact", true);
      draw(document, EditorDocument::Blur, {10.2, 12.8}, {24.1, 26.1});
      draw(document, EditorDocument::Line, {8, 18}, {32, 18});
    };
    EditorDocument document;
    EditorDocument alternate;
    setup(document, QColor(255, 0, 0, 100));
    setup(alternate, Qt::blue);
    const auto redacted = document.render();
    QCOMPARE(redacted, alternate.render());
    QCOMPARE(document.render(true), redacted);
    for (int y = mask.top(); y <= mask.bottom(); ++y) {
      for (int x = mask.left(); x <= mask.right(); ++x) {
        QCOMPARE(redacted.pixelColor(x, y), QColor(Qt::black));
      }
    }
    QCOMPARE(redacted.pixelColor(25, 12), QColor(Qt::white));
    QCOMPARE(redacted.pixelColor(24, 27), QColor(Qt::white));
    QCOMPARE(redacted.pixelColor(30, 18), QColor(Qt::red));

    document.setTool(EditorDocument::Select);
    document.begin({21, 23}, 0);
    document.finish({21, 23});
    QCOMPARE(document.propertyTool(), EditorDocument::Blur);
    QCOMPARE(document.properties().value("strength").toInt(), 7);
    document.setPropertyValue("redact", false);
    QVERIFY(document.render() != redacted);
    document.undo();
    QCOMPARE(document.render(), redacted);
    document.redo();
    QVERIFY(document.render() != redacted);
    document.undo();
    document.begin({21, 23}, 0);
    document.finish({30, 23});
    const auto moved = document.render();
    QCOMPARE(moved.pixelColor(33, 25), QColor(Qt::black));
    document.beginAnnotationResize({33.1, 26.1}, Qt::RightEdge | Qt::BottomEdge);
    document.finish({38.1, 31.1});
    const auto resized = document.render();
    QCOMPARE(resized.pixelColor(38, 31), QColor(Qt::black));
    QCOMPARE(resized.pixelColor(39, 31), QColor(Qt::white));
    document.undo();
    QCOMPARE(document.render(), moved);
    document.redo();
    QCOMPARE(document.render(), resized);
    document.startCrop();
    document.begin({26, 21}, 0);
    document.finish({42, 36});
    document.applyCrop();
    QCOMPARE(document.render(), resized.copy(26, 21, 16, 15));
    document.setTool(EditorDocument::Blur);
    QVERIFY(document.properties().value("redact").toBool());
    document.reset(QImage(48, 40, QImage::Format_RGB32));
    document.setTool(EditorDocument::Blur);
    QVERIFY(!document.properties().value("redact").toBool());
  }

  void resizeBoxes_data() {
    QTest::addColumn<int>("tool");
    QTest::newRow("rectangle") << int(EditorDocument::Rectangle);
    QTest::newRow("ellipse") << int(EditorDocument::Ellipse);
    QTest::newRow("blur") << int(EditorDocument::Blur);
  }

  void resizeBoxes() {
    QFETCH(int, tool);
    QImage original(80, 60, QImage::Format_RGB32);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    draw(document, EditorDocument::Pen, {56, 15}, {56, 49});
    draw(document, EditorDocument::Pen, {64, 15}, {64, 49}, Qt::green);
    draw(document, static_cast<EditorDocument::Tool>(tool), {50, 40}, {20, 10});
    draw(document, EditorDocument::Pen, {70, 15}, {70, 49}, Qt::yellow);
    document.setTool(EditorDocument::Select);
    document.begin({35, 25}, 1);
    document.finish({35, 25});
    const auto before = document.render();
    const auto style = document.properties();
    const QRectF initial(20, 10, 30, 30);
    QCOMPARE(document.selectionBox(), initial);

    // Start off the handle center to verify that resizing uses the pointer delta.
    const QPointF press(49, 39);
    const auto edges = Qt::RightEdge | Qt::BottomEdge;
    document.beginAnnotationResize(press, edges);
    document.move({5, 5});
    QCOMPARE(document.selectionBox(), QRectF(20, 10, 1, 1));
    document.move({120, 90});
    QCOMPARE(document.selectionBox(), QRectF(20, 10, 60, 50));
    const auto preview = document.render(true);
    QVERIFY(preview != before);
    if (tool == EditorDocument::Blur) {
      QVERIFY(preview.pixelColor(56, 30).red() < before.pixelColor(56, 30).red());
      QVERIFY(preview.pixelColor(60, 30).red() > 0);
      QCOMPARE(preview.pixelColor(70, 30), QColor(Qt::yellow));
    }
    document.cancelGesture();
    QCOMPARE(document.selectionBox(), initial);
    QCOMPARE(document.render(), before);

    document.beginAnnotationResize(press, edges);
    document.finish(press);
    document.beginAnnotationResize(press, edges);
    document.finish({120, 90});
    QCOMPARE(document.render(), preview);
    QCOMPARE(document.properties(), style);
    document.undo();
    QCOMPARE(document.render(), before);
    document.undo();
    // One more undo removes the last pen mark, proving cancellation and the click added no history.
    QCOMPARE(document.render().pixelColor(70, 30), QColor(Qt::black));
    document.redo();
    QCOMPARE(document.render(), before);
    document.redo();
    QCOMPARE(document.render(), preview);
  }

  void resizeEndpoints_data() {
    QTest::addColumn<int>("tool");
    QTest::newRow("line") << int(EditorDocument::Line);
    QTest::newRow("arrow") << int(EditorDocument::Arrow);
  }

  void resizeEndpoints() {
    QFETCH(int, tool);
    const auto annotation = static_cast<EditorDocument::Tool>(tool);
    QImage original(80, 60, QImage::Format_RGB32);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    const QPointF tail(10, 20);
    const QPointF tip(50, 20);
    draw(document, annotation, tail, tip);
    document.setTool(EditorDocument::Select);
    document.begin({30, 20}, 1);
    document.finish({30, 20});
    const auto before = document.render();
    const QVariantList initial{tail, tip};
    QCOMPARE(document.selectionEndpoints(), initial);

    document.beginAnnotationResize(tail, 0, 0);
    document.move({-10, 80});
    const QVariantList movedTail{QPointF(0, 60), tip};
    QCOMPARE(document.selectionEndpoints(), movedTail);
    document.move(tip);
    QCOMPARE(document.selectionEndpoints(), movedTail);
    document.cancelGesture();
    QCOMPARE(document.selectionEndpoints(), initial);
    QCOMPARE(document.render(), before);

    document.beginAnnotationResize(tip, 0, 1);
    document.finish(tip);
    document.beginAnnotationResize(tip, 0, 1);
    const QPointF newTip(30, 50);
    document.move(newTip);
    EditorDocument expected;
    expected.reset(original);
    draw(expected, annotation, tail, newTip);
    QCOMPARE(document.render(true), expected.render());
    document.finish(newTip);
    QCOMPARE(document.render(), expected.render());
    document.undo();
    QCOMPARE(document.render(), before);
    document.undo();
    QCOMPARE(document.render(), original);
    document.redo();
    QCOMPARE(document.render(), before);
    document.redo();
    QCOMPARE(document.render(), expected.render());
  }

  void textBoxesCommitMultilineAndKeepHistory() {
    QImage original(400, 200, QImage::Format_RGB32);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    document.setTool(EditorDocument::Text);
    document.begin({20, 20}, 6);
    document.finish({20, 20});
    QVERIFY(document.editingText());
    QVERIFY(document.draftText().isEmpty());
    const auto box = document.textBox();
    QCOMPARE(box.topLeft(), QPointF(20, 20));
    QCOMPARE(document.render(), original);
    document.commitText(QStringLiteral("First\nSecond"));
    QVERIFY(!document.busy());
    const auto committed = document.render();
    QVERIFY(committed.copy(QRect(20, 20, box.width(), box.height() / 2)) !=
            original.copy(QRect(20, 20, box.width(), box.height() / 2)));
    const QRect secondLine(20, 20 + box.height() / 2, box.width(), box.height() / 2);
    QVERIFY(committed.copy(secondLine) != original.copy(secondLine));
    document.undo();
    QCOMPARE(document.render(), original);
    document.redo();
    QCOMPARE(document.render(), committed);

    document.begin({400, 180}, 6);
    document.finish({310, 90});
    QCOMPARE(document.textBox(), QRectF(310, 90, 90, 90));
    document.cancelText();
    QCOMPARE(document.render(), committed);

    document.setTool(EditorDocument::Select);
    document.begin({30, 30}, 6);
    document.finish({30, 30});
    document.editSelectedText();
    QCOMPARE(document.draftText(), QStringLiteral("First\nSecond"));
    document.commitText(QStringLiteral("Revised"));
    QVERIFY(document.render() != committed);
    document.undo();
    QCOMPARE(document.render(), committed);
  }

  void textResizeReflowsAndClipsWithinTransparentPadding() {
    QImage original(200, 120, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::transparent);
    EditorDocument document;
    document.reset(original);
    document.setTool(EditorDocument::Text);
    document.setPropertyValue("size", 20);
    document.begin({10, 10}, 1);
    document.finish({190, 105});
    document.commitText(QStringLiteral("Hello Hello Hello"));
    const auto wide = document.render();
    QVERIFY(wide != original);

    document.setTool(EditorDocument::Select);
    document.begin({50, 40}, 1);
    document.finish({50, 40});
    document.beginTextResize({190, 105}, Qt::RightEdge | Qt::BottomEdge);
    document.move({75, 65});
    const auto narrow = document.render(true);
    QCOMPARE(document.render(), wide);
    QCOMPARE(document.textBox(), QRectF(10, 10, 65, 55));
    const QRect content(14, 14, 57, 47);
    QVERIFY(narrow.copy(QRect(14, 38, 57, 23)) != original.copy(QRect(14, 38, 57, 23)));
    QCOMPARE(wide.copy(QRect(14, 38, 57, 23)), original.copy(QRect(14, 38, 57, 23)));
    for (int y = 0; y < narrow.height(); ++y) {
      for (int x = 0; x < narrow.width(); ++x) {
        if (!content.contains(x, y)) {
          QCOMPARE(narrow.pixel(x, y), original.pixel(x, y));
        }
      }
    }
    document.finish({75, 65});
    QCOMPARE(document.render(), narrow);
    document.undo();
    QCOMPARE(document.render(), wide);
    document.redo();
    QCOMPARE(document.render(), narrow);
  }

  void textResizeDraftGeometryAndCancellation() {
    QImage original(120, 100, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::transparent);
    EditorDocument document;
    document.reset(original);
    document.setTool(EditorDocument::Text);
    document.begin({20, 20}, 1);
    document.finish({100, 80});
    document.commitText(QStringLiteral("Draft"));
    const auto committed = document.render();

    document.setTool(EditorDocument::Select);
    document.begin({30, 30}, 1);
    document.finish({30, 30});
    const auto initial = document.textBox();
    document.beginTextResize(initial.topLeft(), Qt::LeftEdge | Qt::TopEdge);
    document.move({-100, -100});
    QCOMPARE(document.textBox(), QRectF(0, 0, 100, 80));
    document.cancelGesture();
    QCOMPARE(document.textBox(), initial);

    document.editSelectedText();
    QCOMPARE(document.render(true), original);
    document.beginTextResize(initial.bottomRight(), Qt::RightEdge | Qt::BottomEdge);
    document.move({0, 0});
    QCOMPARE(document.textBox(), QRectF(20, 20, 9, 9));
    document.cancelGesture();
    QCOMPARE(document.textBox(), initial);
    QCOMPARE(document.draftText(), QStringLiteral("Draft"));

    document.beginTextResize(initial.bottomRight(), Qt::RightEdge | Qt::BottomEdge);
    document.finish({0, 0});
    QCOMPARE(document.render(), committed);
    document.commitText(document.draftText());
    const auto resized = document.render();
    QVERIFY(resized != committed);
    QCOMPARE(document.textBox(), QRectF(20, 20, 9, 9));
    document.undo();
    QCOMPARE(document.render(), committed);
    document.redo();
    QCOMPARE(document.render(), resized);

    document.begin({24, 24}, 1);
    document.finish({24, 24});
    document.editSelectedText();
    QVERIFY(document.editingText());
    document.beginTextResize(document.textBox().bottomRight(), Qt::RightEdge | Qt::BottomEdge);
    document.move({115, 95});
    document.cancelText();
    QVERIFY(!document.busy());
    QCOMPARE(document.textBox(), QRectF(20, 20, 9, 9));
    QCOMPARE(document.render(), resized);
  }

  void numberBadgeOutlineAndTint_data() {
    QTest::addColumn<bool>("square");
    QTest::newRow("circle") << false;
    QTest::newRow("rounded square") << true;
  }

  void numberBadgeOutlineAndTint() {
    QFETCH(bool, square);
    QImage original(80, 80, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::transparent);
    EditorDocument document;
    document.reset(original);
    document.setTool(EditorDocument::Number);
    document.setPropertyValue("size", 40);
    document.setPropertyValue("square", square);
    draw(document, EditorDocument::Number, {40, 40}, {40, 40});
    const auto badge = document.render();

    QCOMPARE(badge.pixelColor(40, 19), QColor(Qt::transparent));
    QCOMPARE(badge.pixelColor(40, 21), QColor(Qt::red));
    QCOMPARE(badge.pixelColor(40, 24).rgba(), qRgba(92, 0, 0, 240));
  }

  void numberClickJitterAndCancellation() {
    QImage original(100, 80, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    const QPointF start(40, 40);
    draw(document, EditorDocument::Number, start, start);
    const auto badge = document.render();
    document.undo();

    document.begin(start, 6);
    document.move({80, 60});
    QVERIFY(document.render(true) != badge);
    QCOMPARE(document.render(), original);
    document.cancelGesture();
    QCOMPARE(document.render(true), original);
    QVERIFY(!document.canUndo());
    QVERIFY(document.canRedo());

    for (const QPointF end : {QPointF(46, 40), QPointF(43, 44), QPointF(40, 70)}) {
      document.begin(start, 6);
      document.move({80, 60});
      document.finish(end);
      QCOMPARE(document.render(), badge);
      document.undo();
      QCOMPARE(document.render(), original);
    }
  }

  void numberHighlightGeometryAndHistory_data() {
    QTest::addColumn<QPointF>("end");
    QTest::addColumn<int>("top");
    QTest::addColumn<int>("bottom");
    QTest::addColumn<int>("sampleX");
    QTest::newRow("right-minimum-height") << QPointF(100, 44) << 28 << 52 << 80;
    QTest::newRow("left-symmetric-height") << QPointF(20, 20) << 20 << 60 << 40;
  }

  void numberHighlightGeometryAndHistory() {
    QFETCH(QPointF, end);
    QFETCH(int, top);
    QFETCH(int, bottom);
    QFETCH(int, sampleX);
    QImage original(120, 80, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    document.setTool(EditorDocument::Number);
    document.setPropertyValue("color", QColor(Qt::red));
    const QPointF start(60, 40);
    document.begin(start, 6);
    document.move(end);
    const auto preview = document.render(true);
    QCOMPARE(document.render(), original);
    for (const int y : {top - 1, top, bottom - 1, bottom}) {
      QCOMPARE(preview.pixelColor(sampleX, y), QColor(Qt::red));
    }
    for (const int y : {top - 2, top + 1, 40, bottom - 2, bottom + 1}) {
      QCOMPARE(preview.pixelColor(sampleX, y), QColor(Qt::black));
    }
    QCOMPARE(preview.pixelColor(int(end.x()), 40), QColor(Qt::red));
    QCOMPARE(preview.pixelColor(int(end.x()), top - 1), QColor(Qt::black));
    QCOMPARE(preview.pixelColor(60, 32), QColor(87, 0, 0));
    document.finish(end);
    QCOMPARE(document.render(), preview);
    document.undo();
    QCOMPARE(document.render(), original);
    QVERIFY(!document.canUndo());
    document.redo();
    QCOMPARE(document.render(), preview);

    document.setTool(EditorDocument::Select);
    document.begin({qreal(sampleX), qreal(top)}, 1);
    document.finish({qreal(sampleX), qreal(top + 8)});
    const auto moved = document.render();
    QCOMPARE(moved.pixelColor(sampleX, top + 8), QColor(Qt::red));
    QCOMPARE(moved.pixelColor(sampleX, top), QColor(Qt::black));
    document.undo();
    QCOMPARE(document.render(), preview);
    document.redo();
    QCOMPARE(document.render(), moved);
    document.begin({60, 48}, 1);
    document.finish({60, 48});
    document.deleteSelection();
    QCOMPARE(document.render(), original);
  }

  void badgesReuseDeletedHighestNumber() {
    QImage original(80, 40, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    EditorDocument document;
    document.reset(original);
    draw(document, EditorDocument::Number, {16, 20}, {16, 20});
    draw(document, EditorDocument::Number, {48, 20}, {48, 20});
    const auto originalBadges = document.render();
    document.setTool(EditorDocument::Select);
    document.begin({48, 20}, 1);
    document.finish({48, 20});
    document.deleteSelection();
    draw(document, EditorDocument::Number, {48, 20}, {48, 20});
    QCOMPARE(document.render(), originalBadges);
    QVERIFY(originalBadges.copy(4, 8, 24, 24) != originalBadges.copy(36, 8, 24, 24));
  }
};

}  // namespace

QTEST_MAIN(EditorTest)
#include "editor_test.moc"
