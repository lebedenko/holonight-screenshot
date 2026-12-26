#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVirtualObject>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

namespace {

constexpr auto portalService = "org.freedesktop.portal.Desktop";
constexpr auto portalPath = "/org/freedesktop/portal/desktop";

constexpr auto notificationService = "org.freedesktop.Notifications";
constexpr auto notificationPath = "/org/freedesktop/Notifications";

enum class Scenario {
  Success,
  Early,
  Cancel,
  Malformed,
  OutOfRange,
  Disappear,
  ClipboardFailure,
  Missing,
  Reject,
  Timeout
};

QByteArray readFile(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return file.readAll();
}

class Portal final : public QDBusVirtualObject {
 public:
  explicit Portal(Scenario scenario) : scenario_(scenario) {}

  QString introspect(const QString&) const override { return {}; }

  bool handleMessage(const QDBusMessage& message, const QDBusConnection& bus) override {
    if (message.interface() != QStringLiteral("org.freedesktop.portal.Screenshot") ||
        message.member() != QStringLiteral("PickColor") || message.signature() != QStringLiteral("sa{sv}")) {
      return false;
    }
    ++calls;
    // Use a portal-assigned path so the early response must be matched against the method reply.
    const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/test/color");
    QVariantMap results;
    if (scenario_ == Scenario::Malformed) {
      results.insert(QStringLiteral("color"), QStringLiteral("#A6FF00"));
    } else {
      QDBusArgument rgb;
      rgb.beginStructure();
      rgb << (scenario_ == Scenario::OutOfRange ? 1.01 : 0.65) << 1.0 << 0.0;
      rgb.endStructure();
      results.insert(QStringLiteral("color"), QVariant::fromValue(rgb));
    }
    auto response =
        QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"));
    response << (scenario_ == Scenario::Cancel ? 1U : 0U) << results;
    if (scenario_ == Scenario::Early) {
      bus.send(response);
    }
    bus.send(message.createReply(QVariant::fromValue(QDBusObjectPath(path))));
    if (scenario_ == Scenario::Disappear) {
      auto connection = bus;
      QTimer::singleShot(0, this, [connection]() mutable { connection.unregisterService(portalService); });
    } else if (scenario_ != Scenario::Early) {
      bus.send(response);
    }
    return true;
  }

  int calls = 0;

 private:
  Scenario scenario_;
};

class Notifications final : public QDBusVirtualObject {
 public:
  explicit Notifications(Scenario scenario) : scenario_(scenario) {}

  QString introspect(const QString&) const override { return {}; }

  bool handleMessage(const QDBusMessage& message, const QDBusConnection& bus) override {
    if (message.interface() != notificationService || message.member() != "Notify") {
      return false;
    }
    ++calls;
    request = message;
    elapsed.start();
    if (scenario_ == Scenario::Timeout) {
      message.setDelayedReply(true);
    } else if (scenario_ == Scenario::Reject) {
      bus.send(message.createErrorReply(QDBusError::Failed, "Rejected"));
    } else {
      bus.send(message.createReply(QVariant::fromValue(1U)));
    }
    return true;
  }

  int calls = 0;
  QDBusMessage request;
  QElapsedTimer elapsed;

 private:
  Scenario scenario_;
};

class ColorPickerTest final : public QObject {
  Q_OBJECT

 private slots:
  void pickColor_data() {
    QTest::addColumn<Scenario>("scenario");
    QTest::addColumn<int>("exitCode");
    QTest::addColumn<QByteArray>("diagnostic");
    QTest::newRow("success") << Scenario::Success << 0 << QByteArray{};
    QTest::newRow("early-response") << Scenario::Early << 0 << QByteArray{};
    QTest::newRow("no-notification-service") << Scenario::Missing << 0 << QByteArray{};
    QTest::newRow("notification-rejected") << Scenario::Reject << 0 << QByteArray{};
    QTest::newRow("notification-timeout") << Scenario::Timeout << 0 << QByteArray{};
    QTest::newRow("cancel") << Scenario::Cancel << 2 << QByteArray{};
    QTest::newRow("malformed-rgb") << Scenario::Malformed << 1
                                   << QByteArray("The desktop portal returned an invalid sRGB color.");
    QTest::newRow("out-of-range-rgb") << Scenario::OutOfRange << 1
                                      << QByteArray("The desktop portal returned an invalid sRGB color.");
    QTest::newRow("portal-disappears") << Scenario::Disappear << 1
                                       << QByteArray("The desktop portal disappeared during color picking.");
    QTest::newRow("clipboard-failure") << Scenario::ClipboardFailure << 1
                                       << QByteArray("wl-copy failed to accept the color. test clipboard failure");
  }

  void pickColor() {
    QFETCH(Scenario, scenario);
    QFETCH(int, exitCode);
    QFETCH(QByteArray, diagnostic);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile clipboard(dir.filePath("clipboard"));
    QVERIFY(clipboard.open(QIODevice::WriteOnly));
    QCOMPARE(clipboard.write("previous clipboard"), 18);
    clipboard.close();

    QFile helper(dir.filePath("wl-copy"));
    QVERIFY(helper.open(QIODevice::WriteOnly));
    const QByteArray stub = R"(#!/bin/sh
set -eu
printf '%s\n' "$@" >> "$TEST_CLIPBOARD_DIR/arguments"
cat >> "$TEST_CLIPBOARD_DIR/input"
if [ "$TEST_CLIPBOARD_FAIL" = 1 ]; then
  echo 'test clipboard failure' >&2
  exit 1
fi
cp "$TEST_CLIPBOARD_DIR/input" "$TEST_CLIPBOARD_DIR/clipboard"
)";
    QCOMPARE(helper.write(stub), stub.size());
    helper.close();
    QVERIFY(helper.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

    auto bus = QDBusConnection::sessionBus();
    QVERIFY(bus.isConnected());
    Portal portal(scenario);
    Notifications notifications(scenario);
    QVERIFY(bus.registerVirtualObject(portalPath, &portal));
    const auto unregister = qScopeGuard([&] {
      bus.unregisterObject(notificationPath);
      bus.unregisterService(notificationService);
      bus.unregisterObject(portalPath);
      bus.unregisterService(portalService);
    });
    QVERIFY(bus.registerService(portalService));
    if (scenario != Scenario::Missing) {
      QVERIFY(bus.registerVirtualObject(notificationPath, &notifications));
      QVERIFY(bus.registerService(notificationService));
    }

    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("PATH", dir.path() + ":/usr/bin:/bin");
    env.insert("QT_QPA_PLATFORM", "offscreen");
    env.insert("QT_QPA_PLATFORMTHEME", "");
    env.insert("TEST_CLIPBOARD_DIR", dir.path());
    env.insert("TEST_CLIPBOARD_FAIL", scenario == Scenario::ClipboardFailure ? "1" : "0");

    QByteArray errors;
    QProcess picker;
    const auto stop = qScopeGuard([&] {
      if (picker.state() != QProcess::NotRunning) {
        picker.kill();
        picker.waitForFinished(1000);
      }
    });
    picker.setProcessEnvironment(env);
    picker.start(QStringLiteral(COLOR_PICKER_APP), QStringList{});
    QVERIFY2(picker.waitForStarted(), qPrintable(picker.errorString()));
    connect(&picker, &QProcess::readyReadStandardError, &picker, [&] { errors += picker.readAllStandardError(); });

    if (diagnostic.isEmpty()) {
      QTRY_COMPARE_WITH_TIMEOUT(picker.state(), QProcess::NotRunning, 5000);
      QCOMPARE(picker.exitStatus(), QProcess::NormalExit);
      QCOMPARE(picker.exitCode(), exitCode);
    } else {
      // The diagnostic is flushed immediately before entering the modal error dialog.
      QTRY_VERIFY_WITH_TIMEOUT(errors.contains(diagnostic) || picker.state() == QProcess::NotRunning, 5000);
      QVERIFY2(errors.contains(diagnostic), errors.constData());
      QCOMPARE(picker.state(), QProcess::Running);
    }

    QCOMPARE(portal.calls, 1);
    QCOMPARE(notifications.calls, exitCode == 0 && scenario != Scenario::Missing ? 1 : 0);
    if (notifications.calls) {
      if (scenario == Scenario::Timeout) {
        QVERIFY(notifications.elapsed.elapsed() >= 800);
        QVERIFY(notifications.elapsed.elapsed() < 1800);
      }
      QCOMPARE(notifications.request.signature(), "susssasa{sv}i");
      const auto args = notifications.request.arguments();
      QCOMPARE(args.at(0).toString(), "HoloNight Color Picker");
      QCOMPARE(args.at(1).toUInt(), 0U);
      QCOMPARE(args.at(2).toString(), "holonight-color-picker");
      QCOMPARE(args.at(3).toString(), "HoloNight Color Picker");
      QCOMPARE(args.at(4).toString(), "Copied #A6FF00 to clipboard.");
      QVERIFY(args.at(5).toStringList().isEmpty());
      const auto hints = qdbus_cast<QVariantMap>(args.at(6));
      QCOMPARE(hints.value("urgency").metaType(), QMetaType::fromType<uchar>());
      QCOMPARE(hints.value("urgency").toUInt(), 0U);
      QVERIFY(hints.value("suppress-sound").toBool());
      QVERIFY(hints.value("transient").toBool());
      QCOMPARE(args.at(7).toInt(), 1500);
    }
    if (exitCode == 0 || scenario == Scenario::ClipboardFailure) {
      QCOMPARE(readFile(dir.filePath("arguments")), QByteArray("--type\ntext/plain\n"));
      QCOMPARE(readFile(dir.filePath("input")), QByteArray("#A6FF00"));
    } else {
      QVERIFY(!QFile::exists(dir.filePath("arguments")));
      QVERIFY(!QFile::exists(dir.filePath("input")));
    }
    QCOMPARE(readFile(clipboard.fileName()), exitCode == 0 ? QByteArray("#A6FF00") : QByteArray("previous clipboard"));
  }
};

}  // namespace

QTEST_GUILESS_MAIN(ColorPickerTest)
#include "color_picker_test.moc"
