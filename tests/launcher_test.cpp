#include <QAccessible>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QLibraryInfo>
#include <QPalette>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QTest>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <memory>

class FakeWorkflow final : public QObject {
  Q_OBJECT
  Q_PROPERTY(int delayMs MEMBER delayMs NOTIFY preferencesChanged)
  Q_PROPERTY(bool decorationsAvailable MEMBER decorationsAvailable NOTIFY modesChanged)
  Q_PROPERTY(bool includeDecorations MEMBER includeDecorations NOTIFY preferencesChanged)
  Q_PROPERTY(bool openEditor MEMBER openEditor NOTIFY preferencesChanged)
  Q_PROPERTY(bool includeCursor MEMBER includeCursor NOTIFY preferencesChanged)
  Q_PROPERTY(QString page MEMBER page NOTIFY pageChanged)
  Q_PROPERTY(QString target MEMBER target NOTIFY modesChanged)
  Q_PROPERTY(QVariantList modes READ modes NOTIFY modesChanged)
  Q_PROPERTY(QString message READ message NOTIFY messageChanged)
  Q_PROPERTY(QAbstractItemModel* windows READ windows CONSTANT)
  Q_PROPERTY(QString windowSearch MEMBER windowSearch NOTIFY windowSearchChanged)
  Q_PROPERTY(int unfilteredWindowCount READ unfilteredWindowCount CONSTANT)
  Q_PROPERTY(QString selectedWindow MEMBER selectedWindow NOTIFY selectionChanged)

 public:
  QString page = QStringLiteral("launcher");
  QString target;
  QStandardItemModel pickerModel;
  QAbstractItemModel* windows() { return &pickerModel; }
  Q_INVOKABLE int selectedWindowRow() const {
    const auto matches = pickerModel.findItems(selectedWindow, Qt::MatchExactly);
    return matches.isEmpty() ? -1 : matches.first()->row();
  }
  QString windowSearch;
  int unfilteredWindowCount() const { return pickerModel.rowCount(); }
  QString selectedWindow;
  int delayMs = 0;
  bool decorationsAvailable = false;
  bool includeDecorations = false;
  bool includeCursor = false;
  bool openEditor = false;
  int delay = -1;
  bool cursor = false;
  int confirmations = 0;
  int cancellations = 0;

  void addSelectedWindow() {
    selectedWindow = "one";
    pickerModel.setItemRoleNames({{Qt::UserRole, "windowId"},
                                  {Qt::UserRole + 1, "title"},
                                  {Qt::UserRole + 2, "appName"},
                                  {Qt::UserRole + 3, "appIcon"}});
    addWindow(selectedWindow);
  }

  void addWindow(const QString& id) {
    auto* row = new QStandardItem(id);
    row->setData(id, Qt::UserRole);
    row->setData(QString(200, 'W'), Qt::UserRole + 1);
    row->setData("Application", Qt::UserRole + 2);
    row->setData(QString(), Qt::UserRole + 3);
    pickerModel.appendRow(row);
  }

  Q_INVOKABLE void selectWindow(const QString& id) {
    selectedWindow = id;
    emit selectionChanged();
  }

  Q_INVOKABLE void moveSelection(int direction) {
    const int row = std::clamp(selectedWindowRow() + direction, 0, pickerModel.rowCount() - 1);
    selectWindow(pickerModel.item(row)->data(Qt::UserRole).toString());
  }

  Q_INVOKABLE void confirmWindow() {
    ++confirmations;
    setPage({});
  }
  Q_INVOKABLE void cancelPicker() {
    ++cancellations;
    setPage("launcher");
  }

  Q_INVOKABLE void closeWindow() {
    if (page == "picker") {
      QMetaObject::invokeMethod(this, &FakeWorkflow::cancelPicker, Qt::QueuedConnection);
    } else {
      ++launcherCloses;
      setPage({});
    }
  }

  int launcherCloses = 0;

  QVariantList modes() const {
    QVariantList result;
    for (const auto& name : {"area", "window", "screen"}) {
      const bool available = supported.contains(name);
      result.append(QVariantMap{{"name", name},
                                {"available", available},
                                {"reason", !ready || available ? QString() : unavailableReason(name)}});
    }
    return result;
  }

  static QString unavailableReason(const QString& name) {
    return QStringLiteral("Capture unavailable for %1").arg(name);
  }

  void publish(const QStringList& available, const QString& selection) {
    supported = available;
    target = selection;
    ready = true;
    emit modesChanged();
  }

  Q_INVOKABLE void selectMode(const QString& name) {
    target = name;
    emit modesChanged();
  }

  Q_INVOKABLE void startCapture() {
    delay = delayMs;
    cursor = includeCursor;
    setPage({});
  }

  void setPage(const QString& value) {
    page = value;
    emit pageChanged();
  }

  const QString& message() const { return diagnostic; }

  void setMessage(const QString& value) {
    diagnostic = value;
    emit messageChanged();
  }

 signals:
  void pageChanged();
  void preferencesChanged();
  void modesChanged();
  void windowSearchChanged();
  void selectionChanged();
  void messageChanged();

 private:
  QString diagnostic;
  QStringList supported;
  bool ready = false;
};

namespace {
QQuickItem* findItem(QQuickItem* item, const QString& name) {
  if (item->objectName() == name) {
    return item;
  }
  const auto children = item->childItems();
  for (auto* child : children) {
    if (auto* match = findItem(child, name)) {
      return match;
    }
  }
  return nullptr;
}
}  // namespace

static double luminance(QColor color) {
  const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
  return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

class LauncherTest final : public QObject {
  Q_OBJECT

 private slots:
  void bundledIconsLoadWithoutTheme() {
    const auto themePaths = QIcon::themeSearchPaths();
    const auto fallbackPaths = QIcon::fallbackSearchPaths();
    const QScopeGuard restoreThemePaths([&] {
      QIcon::setThemeSearchPaths(themePaths);
      QIcon::setFallbackSearchPaths(fallbackPaths);
    });
    QIcon::setThemeSearchPaths({});
    QIcon::setFallbackSearchPaths({});

    FakeWorkflow workflow;
    workflow.publish({"area", "screen"}, "area");
    workflow.setMessage("Screen capture details");
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/Launcher.qml"));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window);

    const QMap<QString, QString> icons{{"target-area", "region"},
                                       {"target-window", "window"},
                                       {"target-screen", "screen"},
                                       {"capture", "capture"},
                                       {"capture-details-button", "dialog-warning"}};
    for (auto it = icons.cbegin(); it != icons.cend(); ++it) {
      auto* control = findItem(window->contentItem(), it.key());
      QVERIFY2(control, qPrintable(it.key()));
      const QUrl source("qrc:/screenshot/icons/" + it.value() + ".svg");
      const auto images = control->findChildren<QQuickItem*>();
      const auto image = std::ranges::find_if(
          images, [&source](QQuickItem* item) { return item->property("source").toUrl() == source; });
      QVERIFY2(image != images.cend(), qPrintable(source.toString()));
      QTRY_COMPARE((*image)->property("status").toString(), QString("Ready"));
      QVERIFY((*image)->isVisible());
      QCOMPARE((*image)->size(), QSizeF(20, 20));
    }
  }

  void startupGeometry_data() {
    QTest::addColumn<QStringList>("available");
    QTest::addColumn<QString>("selected");
    QTest::newRow("all") << QStringList{"area", "window", "screen"} << QString("area");
    QTest::newRow("partial") << QStringList{"window", "screen"} << QString("screen");
    QTest::newRow("window only") << QStringList{"window"} << QString("window");
    QTest::newRow("none") << QStringList{} << QString();
  }

  void startupGeometry() {
    QFETCH(QStringList, available);
    QFETCH(QString, selected);
    FakeWorkflow workflow;
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window);
    QSignalSpy frames(window, &QQuickWindow::afterAnimating);
    window->requestUpdate();
    QTRY_VERIFY(!frames.isEmpty());

    const auto find = [window](const QString& name) { return findItem(window->contentItem(), name); };
    auto* capture = find("capture");
    QVERIFY(capture && !capture->isEnabled());
    const auto size = window->size();
    const auto minimumHeight = window->minimumHeight();
    const auto capturePosition = capture->mapToScene(QPointF());
    QVERIFY(minimumHeight > 0);
    QVERIFY(capturePosition.y() > 0);
    for (const auto& name : {"area", "window", "screen"}) {
      auto* button = find(QStringLiteral("target-") + name);
      QVERIFY(button && !button->isEnabled());
      auto* accessible = QAccessible::queryAccessibleInterface(button);
      QVERIFY(accessible);
      QVERIFY(accessible->text(QAccessible::Description).isEmpty());
      QVERIFY(!button->property("checked").toBool());
    }
    for (int index = 0; index < 4; ++index) {
      auto* delay = find(QStringLiteral("delay-%1").arg(index));
      QVERIFY(delay && delay->isEnabled());
    }
    auto* cursor = find("include-cursor");
    QVERIFY(cursor && cursor->isEnabled());

    QSignalSpy heights(window, &QQuickWindow::heightChanged);
    QSignalSpy widths(window, &QQuickWindow::widthChanged);
    QSignalSpy minimumHeights(window, &QQuickWindow::minimumHeightChanged);
    QSignalSpy captureMoves(capture, &QQuickItem::yChanged);
    frames.clear();
    workflow.publish(available, selected);
    window->requestUpdate();
    QTRY_VERIFY(!frames.isEmpty());
    QCOMPARE(window->size(), size);
    QCOMPARE(window->minimumHeight(), minimumHeight);
    QCOMPARE(capture->mapToScene(QPointF()), capturePosition);
    QVERIFY(heights.isEmpty() && widths.isEmpty() && minimumHeights.isEmpty() && captureMoves.isEmpty());
    QCOMPARE(capture->isEnabled(), !selected.isEmpty());
    auto* decorations = find("include-decorations");
    QVERIFY(decorations && !decorations->isEnabled());
    workflow.decorationsAvailable = true;
    workflow.publish(available, selected);
    QCOMPARE(decorations->isEnabled(), selected == "window");
    for (const auto& name : {"area", "window", "screen"}) {
      auto* button = find(QStringLiteral("target-") + name);
      const bool supported = available.contains(name);
      QCOMPARE(button->isEnabled(), supported);
      QCOMPARE(button->property("checked").toBool(), selected == name);
      const auto reason = supported ? QString() : FakeWorkflow::unavailableReason(name);
      QCOMPARE(QAccessible::queryAccessibleInterface(button)->text(QAccessible::Description), reason);
      auto* tooltip = button->parentItem()->findChild<QObject*>("availability-tooltip");
      QVERIFY(tooltip);
      QCOMPARE(tooltip->property("text").toString(), reason);
    }
    if (!available.contains("window")) {
      auto* button = find("target-window");
      QTest::mouseMove(window, capture->mapToScene(capture->boundingRect().center()).toPoint());
      QTest::mouseMove(window, button->mapToScene(button->boundingRect().center()).toPoint());
      auto* tooltip = button->parentItem()->findChild<QObject*>("availability-tooltip");
      QTRY_VERIFY(tooltip->property("opened").toBool());
    }
  }

  void keyboardCapture_data() {
    QTest::addColumn<int>("key");
    QTest::addColumn<int>("delay");
    QTest::addColumn<QString>("label");
    QTest::newRow("none") << int(Qt::Key_Return) << 0 << QString("Capture");
    QTest::newRow("three") << int(Qt::Key_Enter) << 3000 << QString("Capture (3 s)");
    QTest::newRow("five") << int(Qt::Key_Return) << 5000 << QString("Capture (5 s)");
    QTest::newRow("ten") << int(Qt::Key_Enter) << 10000 << QString("Capture (10 s)");
  }

  void keyboardCapture() {
    QFETCH(int, key);
    FakeWorkflow workflow;
    QFETCH(int, delay);
    QFETCH(QString, label);
    workflow.delayMs = delay;
    workflow.includeCursor = true;
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window && QTest::qWaitForWindowActive(window));
    auto* capture = findItem(window->contentItem(), "capture");
    QVERIFY(capture && !capture->isEnabled());
    QTest::keyClick(window, static_cast<Qt::Key>(key));
    QCOMPARE(workflow.delay, -1);

    workflow.publish({"window"}, "window");
    QTRY_VERIFY(capture->hasActiveFocus());
    QCOMPARE(capture->property("text").toString(), label);
    auto* accessible = QAccessible::queryAccessibleInterface(capture);
    QVERIFY(accessible);
    QCOMPARE(accessible->text(QAccessible::Name), label);
    QKeyEvent repeat(QEvent::KeyPress, key, Qt::NoModifier, {}, true);
    QCoreApplication::sendEvent(window, &repeat);
    QCOMPARE(workflow.delay, -1);
    QTest::keyClick(window, static_cast<Qt::Key>(key));
    QCOMPARE(workflow.delay, delay);
    QVERIFY(workflow.cursor);
  }

  void pickerGeometryAndCancellation() {
    FakeWorkflow workflow;
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* launcherWindow = qobject_cast<QQuickWindow*>(launcher.get());
    auto* picker = launcher->findChild<QQuickWindow*>("window-picker");
    QVERIFY(launcherWindow && picker);
    QVERIFY(launcherWindow->isVisible());
    QVERIFY(!picker->isVisible());
    QVERIFY(!picker->transientParent());

    for (const auto action : {QStringView(u"button"), QStringView(u"Escape"), QStringView(u"close")}) {
      QSignalSpy frames(picker, &QQuickWindow::afterAnimating);
      workflow.setPage("picker");
      QVERIFY(!launcherWindow->isVisible());
      QVERIFY(picker->isVisible());
      QCOMPARE(picker->size(), QSize(460, 380));
      QVERIFY(QTest::qWaitForWindowActive(picker));
      picker->requestUpdate();
      QTRY_VERIFY(!frames.isEmpty());

      auto* list = findItem(picker->contentItem(), "window-picker-list");
      auto* cancel = findItem(picker->contentItem(), "window-picker-cancel");
      auto* capture = findItem(picker->contentItem(), "window-picker-capture");
      QVERIFY(list && cancel && capture);
      QVERIFY(findItem(picker->contentItem(), "window-picker-search")->hasActiveFocus());
      QVERIFY(!capture->isEnabled());
      const QRectF bounds(QPointF(), QSizeF(picker->size()));
      for (auto* button : {cancel, capture}) {
        const auto rect = button->mapRectToScene(button->boundingRect());
        QVERIFY(button->isVisible() && !rect.isEmpty() && bounds.contains(rect));
      }

      picker->resize(510, 430);
      if (action == u"button") {
        QTest::mouseClick(picker, Qt::LeftButton, Qt::NoModifier,
                          cancel->mapToScene(cancel->boundingRect().center()).toPoint());
      } else if (action == u"Escape") {
        QTest::keyClick(picker, Qt::Key_Escape);
      } else {
        picker->close();
      }
      QTRY_VERIFY(launcherWindow->isVisible());
      QVERIFY(!picker->isVisible());
    }
    QCOMPARE(workflow.cancellations, 3);
  }

  void pickerSelectionContrast() {
    const QPalette original = QGuiApplication::palette();
    const QScopeGuard restore([&] { QGuiApplication::setPalette(original); });
    FakeWorkflow workflow;
    workflow.addSelectedWindow();
    workflow.addWindow("two");
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/Launcher.qml"));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    workflow.setPage("picker");
    auto* window = launcher->findChild<QQuickWindow*>("window-picker");
    QVERIFY(window && QTest::qWaitForWindowActive(window));
    QCOMPARE(window->minimumSize(), QSize(400, 260));
    window->resize(window->minimumSize());
    auto* list = findItem(window->contentItem(), "window-picker-list");
    QVERIFY(list);
    auto* content = list->property("contentItem").value<QQuickItem*>();
    QVERIFY(content);
    const auto row = [&](const QString& id) -> QQuickItem* {
      for (auto* item : content->childItems()) {
        if (item->property("windowId").toString() == id) {
          return item;
        }
      }
      return nullptr;
    };
    QTRY_VERIFY(row("one") && row("two"));
    auto* first = row("one");
    auto* second = row("two");
    const auto background = [](QQuickItem* delegate) { return delegate->property("background").value<QQuickItem*>(); };
    for (auto* delegate : {first, second}) {
      auto* title = findItem(delegate, "window-picker-title");
      auto* subtitle = findItem(delegate, "window-picker-subtitle");
      QVERIFY(title && subtitle && subtitle->isVisible());
      QTRY_VERIFY(title->property("truncated").toBool());
      QVERIFY(background(delegate) && background(delegate)->isVisible());
      QCOMPARE(background(delegate)->property("radius").toDouble(), 8.0);
      QCOMPARE(background(delegate)->childItems().size(), 1);
    }
    const auto ring = [&](QQuickItem* delegate) { return background(delegate)->childItems().first(); };
    const auto color = [](QQuickItem* item) { return item->property("color").value<QColor>(); };
    const auto checkNormal = [&](QQuickItem* delegate) {
      QVERIFY(!delegate->property("highlighted").toBool());
      const auto palette = QGuiApplication::palette();
      QCOMPARE(color(findItem(delegate, "window-picker-title")), palette.color(QPalette::WindowText));
      QCOMPARE(color(findItem(delegate, "window-picker-subtitle")), palette.color(QPalette::PlaceholderText));
    };
    const auto checkSelected = [&](QQuickItem* delegate, double strength) {
      QVERIFY(delegate->property("highlighted").toBool());
      const auto palette = QGuiApplication::palette();
      const auto base = palette.color(QPalette::Window);
      const auto accent = palette.color(QPalette::Accent);
      const double weight = strength * accent.alphaF();
      const auto mix = [weight](int a, int b) { return qRound(a + (b - a) * weight); };
      const auto fill = color(background(delegate));
      QCOMPARE(fill.alpha(), 255);
      QCOMPARE(fill.red(), mix(base.red(), accent.red()));
      QCOMPARE(fill.green(), mix(base.green(), accent.green()));
      QCOMPARE(fill.blue(), mix(base.blue(), accent.blue()));
      const auto contrast = [&](QColor ink) {
        const auto a = luminance(ink);
        const auto b = luminance(fill);
        return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
      };
      const auto text = palette.color(QPalette::WindowText);
      const QColor fallback = contrast(Qt::black) > contrast(Qt::white) ? Qt::black : Qt::white;
      for (const auto* name : {"window-picker-title", "window-picker-subtitle"}) {
        auto* label = findItem(delegate, name);
        QCOMPARE(label->opacity(), 1.0);
        QCOMPARE(color(label), contrast(text) >= 4.5 ? text : fallback);
        QVERIFY(contrast(color(label)) >= 4.5);
      }
    };

    const auto point = [](QQuickItem* item) { return item->mapToScene(item->boundingRect().center()).toPoint(); };
    window->setProperty("pickerHoverEnabled", true);
    const auto setColors = [&](QColor base, QColor accent, QColor text) {
      QPalette palette = original;
      palette.setColor(QPalette::Window, base);
      palette.setColor(QPalette::Accent, accent);
      palette.setColor(QPalette::WindowText, text);
      palette.setColor(QPalette::PlaceholderText, QColor(0x798593));
      QGuiApplication::setPalette(palette);
      auto* roles = first->property("palette").value<QObject*>();
      QVERIFY(roles);
      QTRY_COMPARE(roles->property("windowText").value<QColor>(), text);
      QTRY_COMPARE(roles->property("window").value<QColor>(), base);
      QTRY_COMPARE(roles->property("accent").value<QColor>(), accent);
    };
    setColors(QColor(0x101820), QColor(0x1e58c4), QColor(0x081018));
    QVERIFY(!ring(first)->isVisible());
    QCOMPARE(color(background(first)).rgb(), qRgb(0x12, 0x21, 0x37));
    checkSelected(first, 0.14);
    checkNormal(second);
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(workflow.selectedWindow, QString("two"));
    QVERIFY(!ring(first)->isVisible() && ring(second)->isVisible());
    checkNormal(first);
    checkSelected(second, 0.14);

    QTest::mouseMove(window, point(second));
    QTRY_VERIFY(second->property("hovered").toBool());
    checkSelected(second, 0.20);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(second));
    QVERIFY(second->property("down").toBool());
    checkSelected(second, 0.24);
    setColors(QColor(0xfafafa), QColor(0x2153c9), QColor(0x283344));
    checkSelected(second, 0.24);
    checkNormal(first);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(second));
    QVERIFY(!ring(second)->isVisible());
    checkSelected(second, 0.20);
    QTest::mouseMove(window, QPoint(1, 1));
    QTRY_VERIFY(!second->property("hovered").toBool());
    checkSelected(second, 0.14);

    setColors(QColor(0xf2f2f2), QColor(0xffcc22), QColor(0xfdfdfd));
    checkSelected(second, 0.14);
    setColors(QColor(24, 32, 42, 120), QColor(64, 160, 255, 128), QColor(0xe1ebff));
    checkSelected(second, 0.14);
    QTest::mouseMove(window, point(second));
    QTRY_VERIFY(second->property("hovered").toBool());
    checkSelected(second, 0.20);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point(second));
    checkSelected(second, 0.24);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point(second));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point(first));
    QCOMPARE(workflow.selectedWindow, QString("one"));
    QVERIFY(!ring(first)->isVisible() && !ring(second)->isVisible());
    checkNormal(second);
    checkSelected(first, 0.20);
  }

  void pickerKeyboard_data() {
    QTest::addColumn<int>("key");
    QTest::addColumn<QString>("focus");
    QTest::addColumn<bool>("hasWindow");
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
      for (const auto* focus : {"list", "search", "capture", "cancel", "empty"}) {
        const bool hasWindow = QString(focus) != "empty";
        const QByteArray tag = QByteArray::number(key) + '-' + focus;
        QTest::newRow(tag.constData()) << int(key) << QString(hasWindow ? focus : "list") << hasWindow;
      }
    }
  }

  void pickerKeyboard() {
    QFETCH(int, key);
    QFETCH(QString, focus);
    QFETCH(bool, hasWindow);
    FakeWorkflow workflow;
    if (hasWindow) {
      workflow.addSelectedWindow();
    }
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/Launcher.qml"));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    workflow.setPage("picker");
    auto* window = launcher->findChild<QQuickWindow*>("window-picker");
    QVERIFY(window && QTest::qWaitForWindowActive(window));
    auto* search = findItem(window->contentItem(), "window-picker-search");
    QVERIFY(search);
    QTRY_VERIFY(search->hasActiveFocus());
    auto* control = findItem(window->contentItem(), "window-picker-" + focus);
    QVERIFY(control);
    control->forceActiveFocus(Qt::TabFocusReason);
    QVERIFY(control->hasActiveFocus());

    QKeyEvent repeat(QEvent::KeyPress, key, Qt::NoModifier, {}, true);
    QCoreApplication::sendEvent(window, &repeat);
    QCOMPARE(workflow.confirmations, 0);
    QCOMPARE(workflow.cancellations, 0);

    QTest::keyClick(window, static_cast<Qt::Key>(key));
    QCOMPARE(workflow.confirmations, hasWindow && focus != "cancel" ? 1 : 0);
    QCOMPARE(workflow.cancellations, focus == "cancel" ? 1 : 0);
    QCOMPARE(window->isVisible(), !hasWindow);
  }

  void editorCheckboxReplacesCustomDelayAndDirectSave() {
    FakeWorkflow workflow;
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window && QTest::qWaitForWindowActive(window));
    auto* checkbox = findItem(window->contentItem(), "open-editor");
    QVERIFY(checkbox);
    QVERIFY(!checkbox->property("checked").toBool());
    QVERIFY(!findItem(window->contentItem(), "delay-custom"));
    QVERIFY(!findItem(window->contentItem(), "save-directly"));
    checkbox->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(workflow.openEditor);
  }

  void diagnosticPopover_data() {
    QTest::addColumn<bool>("minimum");
    QTest::newRow("minimum") << true;
    QTest::newRow("default") << false;
  }

  void diagnosticPopover() {
    FakeWorkflow workflow;
    workflow.publish({"screen"}, "screen");
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window);
    QFETCH(bool, minimum);
    if (minimum) {
      window->setWidth(window->minimumWidth());
    }
    QVERIFY(QTest::qWaitForWindowActive(window));
    auto* capture = findItem(window->contentItem(), "capture");
    auto* cursor = findItem(window->contentItem(), "include-cursor");
    auto* button = findItem(window->contentItem(), "capture-details-button");
    auto* popup = launcher->findChild<QObject*>("capture-details-popup");
    QVERIFY(capture && cursor && button && popup);
    QVERIFY(!button->isVisible());
    QCOMPARE(window->width(), minimum ? window->minimumWidth() : 460);
    if (launcher->property("warningPalette").value<QObject*>() == nullptr) {
      auto* palette = launcher->property("palette").value<QObject*>();
      QVERIFY(palette);
      QCOMPARE(button->property("iconColor").value<QColor>(), palette->property("windowText").value<QColor>());
    }

    QSignalSpy frames(window, &QQuickWindow::afterAnimating);
    window->requestUpdate();
    QTRY_VERIFY(!frames.isEmpty());
    const auto size = window->size();
    const auto minimumHeight = window->minimumHeight();
    const auto capturePosition = capture->mapToScene({});
    QSignalSpy heights(window, &QQuickWindow::heightChanged);
    QSignalSpy widths(window, &QQuickWindow::widthChanged);
    QSignalSpy minimumHeights(window, &QQuickWindow::minimumHeightChanged);
    QSignalSpy captureMoves(capture, &QQuickItem::yChanged);
    const auto opened = [popup] { return popup->property("opened").toBool(); };
    const auto checkGeometry = [&] {
      QCOMPARE(window->size(), size);
      QCOMPARE(window->minimumHeight(), minimumHeight);
      QCOMPARE(capture->mapToScene({}), capturePosition);
      QVERIFY(heights.isEmpty() && widths.isEmpty() && minimumHeights.isEmpty() && captureMoves.isEmpty());
    };

    for (const auto& message : {QString("Capture failed"), QString("Capture failed\n") + QString(160, 'W') +
                                                               QString("A second line of details.\n").repeated(20)}) {
      cursor->forceActiveFocus(Qt::TabFocusReason);
      workflow.setMessage(message);
      QTRY_VERIFY(opened());
      checkGeometry();
      QTest::keyClick(window, Qt::Key_Escape);
      QTRY_VERIFY(!opened() && capture->hasActiveFocus());
      QKeyEvent repeat(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier, {}, true);
      QCoreApplication::sendEvent(window, &repeat);
      QVERIFY(window->isVisible());
      QTRY_VERIFY(button->isVisible());
      auto* accessible = QAccessible::queryAccessibleInterface(button);
      QVERIFY(accessible);
      QCOMPARE(accessible->text(QAccessible::Name), QString("Show capture details"));
      checkGeometry();

      cursor->forceActiveFocus(Qt::TabFocusReason);
      QTest::keyClick(window, Qt::Key_Tab);
      QTRY_VERIFY(button->hasActiveFocus());
      QVERIFY(button->property("visualFocus").toBool());
      QTest::keyClick(window, Qt::Key_Space);
      QTRY_VERIFY(opened());
      auto* label = findItem(window->contentItem(), "capture-diagnostic");
      auto* scroll = findItem(window->contentItem(), "capture-details-scroll");
      QVERIFY(label && scroll);
      QCOMPARE(label->property("text").toString(), message);
      if (message.contains('\n')) {
        QVERIFY(label->property("lineCount").toInt() > message.count('\n') + 1);
        QVERIFY(scroll->property("contentHeight").toReal() > scroll->height());
      }
      checkGeometry();
      QTest::keyClick(window, Qt::Key_Escape);
      QTRY_VERIFY(!opened());
      QTRY_VERIFY(button->hasActiveFocus());
      checkGeometry();

      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        button->mapToScene(button->boundingRect().center()).toPoint());
      QTRY_VERIFY(opened());
      workflow.setMessage({});
      QTRY_VERIFY(!opened() && !button->isVisible());
      checkGeometry();
    }

    workflow.setMessage("Stale");
    workflow.setMessage({});
    QCoreApplication::processEvents();
    QVERIFY(!popup->property("visible").toBool());
    workflow.setMessage("Capture failed");
    QTRY_VERIFY(opened());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(1, window->height() - 1));
    QTRY_VERIFY(!opened());
    button->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(opened());
    workflow.setPage({});
    QTRY_VERIFY(!opened() && !window->isVisible());
    workflow.setMessage("Hidden failure");
    workflow.setPage("launcher");
    QVERIFY(QTest::qWaitForWindowActive(window));
    QTRY_VERIFY(opened());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(capture->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!window->isVisible());
    workflow.setMessage("Hidden failure");
    workflow.setPage("launcher");
    QVERIFY(QTest::qWaitForWindowActive(window));
    QTRY_VERIFY(opened());
    checkGeometry();
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(capture->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!window->isVisible());
    QCOMPARE(workflow.launcherCloses, 1);
  }

  void interactionStates() {
    FakeWorkflow workflow;
    workflow.publish({"area", "screen"}, "area");
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/screenshot/Launcher.qml"));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window && QTest::qWaitForWindowActive(window));
    for (const auto* name : {"target-area", "delay-0", "capture", "target-screen"}) {
      auto* button = findItem(window->contentItem(), name);
      QVERIFY(button);
      auto* surface = button->property("background").value<QQuickItem*>();
      auto* ring = findItem(button, "interaction-focus");
      auto* palette = button->property("palette").value<QObject*>();
      QVERIFY(surface && ring && palette);
      const bool filled = button->property("checked").toBool() || button->property("primary").toBool();
      const auto color = [&] { return surface->property("color").value<QColor>(); };
      const auto check = [&] {
        const auto ink = button->property("foreground").value<QColor>();
        QCOMPARE(button->property("iconColor").value<QColor>(), ink);
        if (filled) {
          QCOMPARE(color().alpha(), 255);
          QCOMPARE(ink.alpha(), 255);
          const auto a = luminance(ink);
          const auto b = luminance(color());
          QVERIFY((std::max(a, b) + 0.05) / (std::min(a, b) + 0.05) >= 4.5);
        }
      };
      QTest::mouseMove(window, QPoint(1, 1));
      button->forceActiveFocus(Qt::TabFocusReason);
      QVERIFY(ring->isVisible());
      const auto rest = color();
      QCOMPARE(rest, filled ? palette->property("accent").value<QColor>() : QColor(Qt::transparent));
      check();
      const auto point = button->mapToScene(button->boundingRect().center()).toPoint();
      QTest::mouseMove(window, point);
      QTRY_VERIFY(button->property("hovered").toBool());
      QVERIFY(ring->isVisible());
      const auto hover = color();
      QVERIFY(hover != rest);
      check();
      findItem(window->contentItem(), "include-cursor")->forceActiveFocus();
      QVERIFY(!ring->isVisible());
      QTest::mousePress(window, Qt::LeftButton, {}, point);
      QVERIFY(color() != hover && color() != rest);
      check();
      QTest::mouseRelease(window, Qt::LeftButton, {}, QPoint(1, 1));
      QVERIFY(!ring->isVisible());
      if (button->property("checked").toBool()) {
        button->setEnabled(false);
        QVERIFY(button->property("checked").toBool());
        QVERIFY(!ring->isVisible());
        QCOMPARE(color(), QColor(Qt::transparent));
        button->setEnabled(true);
        QCOMPARE(color(), rest);
      }
    }
  }

  void interactionAndLivePalette() {
    FakeWorkflow workflow;
    QTemporaryDir imports;
    QQmlEngine engine;
    // Exercise standalone Qt even when the optional modules are installed.
    if (QQuickStyle::name() == "Basic" || QQuickStyle::name() == "Fusion") {
      QVERIFY(imports.isValid());
      for (const auto* module : {"QtQuick", "QtQml", "Qt"}) {
        const auto path = QLibraryInfo::path(QLibraryInfo::QmlImportsPath) + "/" + module;
        if (QFile::exists(path)) {
          QVERIFY(QFile::link(path, imports.filePath(module)));
        }
      }
      engine.setImportPathList({imports.path(), "qrc:/qt/qml"});
    }
    QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
    std::unique_ptr<QObject> launcher(
        component.createWithInitialProperties({{"workflow", QVariant::fromValue(&workflow)}}));
    QVERIFY2(launcher, qPrintable(component.errorString()));
    auto* window = qobject_cast<QQuickWindow*>(launcher.get());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowActive(window));

    const auto find = [window](const QString& name) { return findItem(window->contentItem(), name); };
    const auto checked = [](const QQuickItem* button) { return button->property("checked").toBool(); };
    const auto click = [window](QQuickItem* item) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        item->mapToScene(item->boundingRect().center()).toPoint());
    };
    auto* capture = find("capture");
    auto* region = find("target-area");
    auto* unavailable = find("target-window");
    auto* screen = find("target-screen");
    auto* none = find("delay-0");
    auto* fiveSeconds = find("delay-2");
    auto* cursor = find("include-cursor");
    QVERIFY(capture && region && unavailable && screen && none && fiveSeconds && cursor);
    QVERIFY(!capture->isEnabled());
    QVERIFY(checked(none));
    QVERIFY(!unavailable->isEnabled());
    click(unavailable);
    QVERIFY(workflow.target.isEmpty());
    click(fiveSeconds);
    QVERIFY(checked(fiveSeconds));
    click(cursor);
    QVERIFY(checked(cursor));
    workflow.publish({"area", "screen"}, "area");
    click(region);
    QCOMPARE(workflow.target, QStringLiteral("area"));
    QVERIFY(checked(find("target-area")));

    screen = find("target-screen");
    QVERIFY(screen);
    screen->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    QCOMPARE(workflow.target, QStringLiteral("screen"));
    QVERIFY(checked(find("target-screen")));
    QVERIFY(capture->isEnabled());
    QVERIFY(checked(fiveSeconds));
    click(fiveSeconds);
    QVERIFY(checked(fiveSeconds));
    QVERIFY(checked(cursor));

    const QPalette originalPalette = QGuiApplication::palette();
    const auto restore = qScopeGuard([&] { QGuiApplication::setPalette(originalPalette); });
    QPalette changedPalette = originalPalette;
    changedPalette.setColor(QPalette::Highlight, QColor(0x563d93));
    changedPalette.setColor(QPalette::HighlightedText, QColor(0xfff1d0));
    changedPalette.setColor(QPalette::Accent, QColor(0xf4eb23));
    QGuiApplication::setPalette(changedPalette);
    auto* captureBackground = capture->property("background").value<QQuickItem*>();
    QVERIFY(captureBackground);
    QTRY_COMPARE(captureBackground->property("color").value<QColor>(), QColor(0xf4eb23));
    QCOMPARE(window->property("countdownAccent").value<QColor>(), QColor(0xf4eb23));
    QCOMPARE(capture->property("foreground").value<QColor>(), QColor(Qt::black));
    auto* palette = capture->property("palette").value<QObject*>();
    QVERIFY(palette);
    auto* selected = find("target-screen")->property("background").value<QQuickItem*>();
    QVERIFY(selected);
    QCOMPARE(selected->property("color").value<QColor>(), QColor(0xf4eb23));
    QVERIFY(palette->setProperty("accent", QColor(Qt::transparent)));
    QCOMPARE(captureBackground->property("color").value<QColor>(), QColor(Qt::transparent));
    changedPalette.setColor(QPalette::Accent, QColor(0x173475));
    QGuiApplication::setPalette(changedPalette);
    QTRY_COMPARE(selected->property("color").value<QColor>(), QColor(0x173475));
    QCOMPARE(window->property("countdownAccent").value<QColor>(), QColor(0x173475));
    QCOMPARE(captureBackground->property("color").value<QColor>(), QColor(Qt::transparent));
    QVERIFY(checked(find("target-screen")));
    QVERIFY(checked(fiveSeconds));
    QGuiApplication::setPalette(originalPalette);

    capture->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    QCOMPARE(workflow.delay, 5000);
    QVERIFY(workflow.cursor);
    QTRY_VERIFY(!window->isVisible());
    workflow.setPage(QStringLiteral("launcher"));
    QTRY_VERIFY(window->isVisible());
    QVERIFY(checked(fiveSeconds));
  }
};

QTEST_MAIN(LauncherTest)
#include "launcher_test.moc"
