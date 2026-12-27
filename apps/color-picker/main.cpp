#include <QApplication>
#include <QColor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr QLatin1StringView portal("org.freedesktop.portal.Desktop");
constexpr QLatin1StringView requestInterface("org.freedesktop.portal.Request");
constexpr int callTimeoutMs = 5000;

QString clipboardText(const QVariant& value) {
  if (value.metaType() != QMetaType::fromType<QDBusArgument>()) {
    return {};
  }
  const auto argument = value.value<QDBusArgument>();
  if (argument.currentSignature() != QStringLiteral("(ddd)")) {
    return {};
  }
  std::array<double, 3> channels{};
  argument.beginStructure();
  for (auto& channel : channels) {
    argument >> channel;
  }
  argument.endStructure();
  if (!std::ranges::all_of(channels,
                           [](double channel) { return std::isfinite(channel) && channel >= 0 && channel <= 1; })) {
    return {};
  }
  const auto byte = [](double channel) { return qRound(channel * 255); };
  return QColor::fromRgb(byte(channels[0]), byte(channels[1]), byte(channels[2])).name().toUpper();
}

QString copyColor(const QString& hex) {
  QProcess helper;
  helper.setStandardOutputFile(QProcess::nullDevice());
  helper.start(QStringLiteral("wl-copy"), {QStringLiteral("--type"), QStringLiteral("text/plain")});
  if (!helper.waitForStarted(callTimeoutMs)) {
    return QStringLiteral("Could not start wl-copy. %1").arg(helper.errorString());
  }
  const auto bytes = hex.toLatin1();
  const auto written = helper.write(bytes);
  helper.closeWriteChannel();
  if (!helper.waitForFinished(callTimeoutMs)) {
    helper.kill();
    helper.waitForFinished(callTimeoutMs);
    return QStringLiteral("wl-copy did not finish successfully. %1").arg(helper.errorString());
  }
  if (written != bytes.size() || helper.exitStatus() != QProcess::NormalExit || helper.exitCode() != 0) {
    return QStringLiteral("wl-copy failed to accept the color. %1")
        .arg(QString::fromLocal8Bit(helper.readAllStandardError()).trimmed());
  }
  return {};
}

class Picker final : public QObject {
  Q_OBJECT

 public:
  void start() {
    if (!bus_.isConnected()) {
      fail(QStringLiteral("Could not connect to the session bus. %1").arg(bus_.lastError().message()));
      return;
    }
    connect(&service_, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString&, const QString& oldOwner, const QString&) {
              if (!done_ && !oldOwner.isEmpty()) {
                fail(QStringLiteral("The desktop portal disappeared during color picking."));
              }
            });

    const auto token = QStringLiteral("holonight_") + QUuid::createUuid().toString(QUuid::Id128);
    // clang-format off
    const auto* responseSlot = SLOT(response(uint,QVariantMap,QDBusMessage));
    // clang-format on
    // Listen before the call, including for older brokers that reply with a different path.
    if (!bus_.connect(portal, {}, requestInterface, QStringLiteral("Response"), this, responseSlot)) {
      fail(QStringLiteral("Could not subscribe to the desktop portal response."));
      return;
    }
    auto call = QDBusMessage::createMethodCall(portal, QStringLiteral("/org/freedesktop/portal/desktop"),
                                               QStringLiteral("org.freedesktop.portal.Screenshot"),
                                               QStringLiteral("PickColor"));
    call << QString{} << QVariantMap{{QStringLiteral("handle_token"), token}};
    auto* pending = new QDBusPendingCallWatcher(bus_.asyncCall(call, callTimeoutMs), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [this, responseSlot](QDBusPendingCallWatcher* watcher) {
      const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
      watcher->deleteLater();
      if (done_) {
        return;
      }
      if (reply.isError()) {
        fail(QStringLiteral("PickColor failed. %1").arg(reply.error().message()));
        return;
      }
      path_ = reply.value().path();
      if (!bus_.connect(portal, path_, requestInterface, QStringLiteral("Response"), this, responseSlot)) {
        fail(QStringLiteral("Could not subscribe to the returned desktop portal request."));
        return;
      }
      bus_.disconnect(portal, {}, requestInterface, QStringLiteral("Response"), this, responseSlot);
      const auto early = early_.constFind(path_);
      if (early != early_.cend()) {
        complete(early->first, early->second);
      }
      early_.clear();
    });
  }

 private slots:
  void response(uint code, const QVariantMap& results, const QDBusMessage& message) {
    if (done_) {
      return;
    }
    if (path_.isEmpty()) {
      if (!early_.contains(message.path())) {
        early_.insert(message.path(), std::make_pair(code, results));
      }
    } else if (message.path() == path_) {
      complete(code, results);
    }
  }

 private:
  void complete(uint code, const QVariantMap& results) {
    done_ = true;
    if (code == 1) {
      QCoreApplication::exit(2);
      return;
    }
    if (code != 0) {
      fail(QStringLiteral("The desktop portal returned PickColor response %1.").arg(code));
      return;
    }
    const auto hex = clipboardText(results.value(QStringLiteral("color")));
    if (hex.isEmpty()) {
      fail(QStringLiteral("The desktop portal returned an invalid sRGB color."));
      return;
    }
    const auto error = copyColor(hex);
    if (!error.isEmpty()) {
      fail(error);
      return;
    }
    notifyCopied(hex);
  }

  void notifyCopied(const QString& hex) {
    auto message = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
        QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    const QVariantMap hints{{QStringLiteral("urgency"), QVariant::fromValue(uchar{0})},
                            {QStringLiteral("suppress-sound"), true},
                            {QStringLiteral("transient"), true}};
    const auto appName = tr("HoloNight Color Picker");
    message.setArguments({appName, uint{0}, QStringLiteral("holonight-color-picker"), appName,
                          tr("Copied %1 to clipboard.").arg(hex), QStringList{}, hints, 1500});
    // Clipboard success is final, regardless of the notification service's reply.
    auto* pending = new QDBusPendingCallWatcher(bus_.asyncCall(message, 1000), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [] { QCoreApplication::exit(0); });
    // The stack-owned Picker destroys its child watcher when the event loop exits.
  }  // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks)

  void fail(const QString& error) {
    done_ = true;
    QTextStream(stderr) << error << Qt::endl;
    QMessageBox dialog(QMessageBox::Critical, tr("HoloNight Color Picker"), error, QMessageBox::Ok);
    dialog.setTextFormat(Qt::PlainText);
    dialog.exec();
    QCoreApplication::exit(1);
  }

  QDBusConnection bus_ = QDBusConnection::sessionBus();
  QDBusServiceWatcher service_{portal, bus_, QDBusServiceWatcher::WatchForOwnerChange};
  QHash<QString, std::pair<uint, QVariantMap>> early_;
  QString path_;
  bool done_ = false;
};

}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  const auto desktopId = QStringLiteral("org.holonight.ColorPicker");
  if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, desktopId + QStringLiteral(".desktop")).isEmpty()) {
    app.setDesktopFileName(desktopId);
  }
  app.setQuitOnLastWindowClosed(false);
  Picker picker;
  QTimer::singleShot(0, &picker, &Picker::start);
  return app.exec();
}

#include "main.moc"
