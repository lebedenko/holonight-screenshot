#include "workflow.h"

#include "capture_controller.h"
#include "countdown.h"
#include "grim_acquisition.h"
#include "png_output.h"
#include "region_overlay.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QEnterEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaEnum>
#include <QMouseEvent>
#include <QPixmap>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickImageProvider>
#include <QScopedValueRollback>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QWindow>

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

namespace screenshot {
namespace {

constexpr QLatin1StringView portalService("org.freedesktop.portal.Desktop");
constexpr QLatin1StringView portalDesktop("/org/freedesktop/portal/desktop");
constexpr QLatin1StringView portalRequest("org.freedesktop.portal.Request");

const char* colorPickResponseSlot() {
  // Keep the D-Bus slot signature normalized.
  // clang-format off
  return SLOT(colorPickResponse(uint,QVariantMap,QDBusMessage));
  // clang-format on
}

void closePortalRequest(const QString& path) {
  QDBusConnection::sessionBus().asyncCall(
      QDBusMessage::createMethodCall(portalService, path, portalRequest, QStringLiteral("Close")));
}

constexpr std::array launcherTargets{CaptureTarget::Area, CaptureTarget::Screen, CaptureTarget::Window};

void savePreference(const QString& key, const QVariant& value) {
  QSettings settings(statePath("launcher.ini"), QSettings::IniFormat);
  settings.setValue(key, value);
  settings.sync();
  if (settings.status() != QSettings::NoError) {
    qWarning() << "Could not save launcher preference" << key << "to" << settings.fileName();
  }
}

enum class SettingType { Color, Boolean, Integer, Family };

struct ToolSetting {
  const char* key = "";
  EditorDocument::Tool tool = EditorDocument::Select;
  SettingType type = SettingType::Integer;
  int minimum = 1;
  int maximum = 256;

  QString path() const {
    const auto name = QMetaEnum::fromType<EditorDocument::Tool>().valueToKey(tool);
    return QStringLiteral("tools/%1/%2").arg(QString::fromLatin1(name).toLower(), QString::fromLatin1(key));
  }

  QVariant validated(const QVariant& value) const {
    switch (type) {
      case SettingType::Color: {
        const auto color = value.value<QColor>();
        return color.isValid() ? QVariant(color) : QVariant();
      }
      case SettingType::Boolean: {
        const auto text = value.toString();
        if (text == "true" || text == "false") {
          return text == "true";
        }
        return {};
      }
      case SettingType::Family: {
        const auto family = value.toString();
        return family.trimmed().isEmpty() ? QVariant() : QVariant(family);
      }
      case SettingType::Integer: {
        bool ok = false;
        const int number = value.toString().toInt(&ok);
        return ok && number >= minimum && number <= maximum ? QVariant(number) : QVariant();
      }
    }
    return {};
  }
};

using Tool = EditorDocument::Tool;
constexpr ToolSetting toolSettings[] = {
    {"color", Tool::Pen, SettingType::Color},
    {"width", Tool::Pen, SettingType::Integer},
    {"color", Tool::Rectangle, SettingType::Color},
    {"width", Tool::Rectangle, SettingType::Integer},
    {"fill", Tool::Rectangle, SettingType::Color},
    {"radius", Tool::Rectangle, SettingType::Integer, 0},
    {"color", Tool::Ellipse, SettingType::Color},
    {"width", Tool::Ellipse, SettingType::Integer},
    {"fill", Tool::Ellipse, SettingType::Color},
    {"color", Tool::Arrow, SettingType::Color},
    {"width", Tool::Arrow, SettingType::Integer},
    {"color", Tool::Line, SettingType::Color},
    {"width", Tool::Line, SettingType::Integer},
    {"color", Tool::Text, SettingType::Color},
    {"family", Tool::Text, SettingType::Family},
    {"size", Tool::Text, SettingType::Integer},
    {"weight", Tool::Text, SettingType::Integer, 1, 1000},
    {"italic", Tool::Text, SettingType::Boolean},
    {"color", Tool::Number, SettingType::Color},
    {"size", Tool::Number, SettingType::Integer},
    {"square", Tool::Number, SettingType::Boolean},
    {"family", Tool::Number, SettingType::Family},
    {"weight", Tool::Number, SettingType::Integer, 1, 1000},
    {"italic", Tool::Number, SettingType::Boolean},
    {"strength", Tool::Blur, SettingType::Integer},
    {"color", Tool::AnnotationBox, SettingType::Color},
    {"family", Tool::AnnotationBox, SettingType::Family},
    {"size", Tool::AnnotationBox, SettingType::Integer},
    {"weight", Tool::AnnotationBox, SettingType::Integer, 1, 1000},
    {"italic", Tool::AnnotationBox, SettingType::Boolean},
};

EditorDocument::ToolDefaults loadToolDefaults() {
  const QSettings state(statePath("editor.ini"), QSettings::IniFormat);
  EditorDocument::ToolDefaults defaults;
  for (const auto& setting : toolSettings) {
    const auto value = setting.validated(state.value(setting.path()));
    if (value.isValid()) {
      defaults[setting.tool].insert(QString::fromLatin1(setting.key), value);
    }
  }
  return defaults;
}

void saveToolDefault(Tool tool, const QString& key, const QVariant& value) {
  const auto* setting = std::ranges::find_if(toolSettings, [&](const ToolSetting& setting) {
    return setting.tool == tool && key == QString::fromLatin1(setting.key);
  });
  if (setting == std::end(toolSettings)) {
    return;
  }

  const auto path = setting->path();
  QSettings state(statePath("editor.ini"), QSettings::IniFormat);
  state.setValue(path, value);
  state.sync();
  if (state.status() != QSettings::NoError) {
    qWarning() << "Could not save editor tool setting" << path << "to" << state.fileName();
  }
}

void exitWithError(const QString& reason) {
  QTextStream(stderr) << reason << Qt::endl;
  QCoreApplication::exit(1);
}

void notifyOutput(QObject* context, const QString& title, const QString& body, std::function<void()> done = {}) {
  const auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    if (done) {
      done();
    }
    return;
  }
  auto message = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
      QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
  message.setArguments({QStringLiteral("HoloNight Screenshot"), uint{0}, QStringLiteral("holonight-screenshot"), title,
                        body.toHtmlEscaped(), QStringList{}, QVariantMap{}, -1});
  constexpr int cliNotificationTimeoutMs = 1000;
  auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, done ? cliNotificationTimeoutMs : -1), context);
  QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context,
                   [done = std::move(done)](QDBusPendingCallWatcher* finished) {
                     const QDBusPendingReply<uint> reply = *finished;
                     if (reply.isError()) {
                       qWarning() << "Could not deliver screenshot notification:" << reply.error().message();
                     }
                     finished->deleteLater();
                     if (done) {
                       done();
                     }
                   });
  // The Qt parent also destroys the watcher if the call is still pending at shutdown.
}  // NOLINT(clang-analyzer-cplusplus.NewDeleteLeaks)

struct ApplicationMetadata {
  QString name;
  QString icon;
};

ApplicationMetadata applicationMetadata(const QString& appId) {
  if (appId.isEmpty() || appId.contains(u'/')) {
    return {appId, {}};
  }
  const auto desktopFile = appId.endsWith(".desktop") ? appId : appId + ".desktop";
  const auto path = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "applications/" + desktopFile);
  if (path.isEmpty()) {
    return {appId, {}};
  }
  const QSettings desktopEntry(path, QSettings::IniFormat);
  const auto name = desktopEntry.value("Desktop Entry/Name").toString();
  return {name.isEmpty() ? appId : name, desktopEntry.value("Desktop Entry/Icon").toString()};
}

void suppressHyprlandCloseAnimation(QObject* context, std::function<void(bool)> done) {
  auto* process = new QProcess(context);
  const auto selector = QStringLiteral("pid:%1").arg(QCoreApplication::applicationPid());
  const auto applyLegacy = [process, selector](const QString& property) {
    process->start(QStringLiteral("hyprctl"), {QStringLiteral("setprop"), selector, property, QStringLiteral("1")});
  };
  const auto finish = [process, done = std::move(done)](bool ok) {
    process->deleteLater();
    done(ok);
  };
  auto* deadline = new QTimer(process);
  deadline->setSingleShot(true);
  QObject::connect(deadline, &QTimer::timeout, process, &QProcess::kill);
  QObject::connect(
      process, &QProcess::finished, process,
      [process, deadline, applyLegacy, finish, legacyAttempt = 0](int code, QProcess::ExitStatus status) mutable {
        const auto reply = process->readAllStandardOutput().trimmed();
        if (deadline->isActive() && status == QProcess::NormalExit) {
          if (code == 0 && reply == "ok") {
            finish(true);
            return;
          }
          // Hyprland used two property spellings before switching to Lua dispatchers.
          if (legacyAttempt < 2) {
            applyLegacy(++legacyAttempt == 1 ? QStringLiteral("no_anim") : QStringLiteral("noanim"));
            return;
          }
        }
        finish(false);
      });
  QObject::connect(process, &QProcess::errorOccurred, process, [finish](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
      finish(false);
    }
  });
  deadline->start(2000);
  process->start(
      QStringLiteral("hyprctl"),
      {QStringLiteral("dispatch"),
       QStringLiteral(R"(hl.dsp.window.set_prop({ window = "%1", prop = "no_anim", value = "1" }))").arg(selector)});
}

class WindowIcon final : public QQuickImageProvider {
 public:
  WindowIcon() : QQuickImageProvider(Pixmap) {}

  QPixmap requestPixmap(const QString& id, QSize* size, const QSize& requestedSize) override {
    const auto icon = QIcon::fromTheme(QUrl::fromPercentEncoding(id.toUtf8()));
    const auto targetSize = requestedSize.isEmpty() ? QSize(24, 24) : requestedSize;
    auto pixmap = icon.pixmap(targetSize, 1.0);
    if (pixmap.isNull()) {
      // An unresolved app icon is an empty slot, which is normal for windows without a matching icon.
      pixmap = QPixmap(1, 1);
      pixmap.fill(Qt::transparent);
    }
    if (size) {
      *size = pixmap.size();
    }
    return pixmap;
  }
};

class EditorImage final : public QQuickImageProvider {
 public:
  explicit EditorImage(const EditorDocument& document) : QQuickImageProvider(Image), document_(document) {}

  QImage requestImage(const QString&, QSize* size, const QSize&) override {
    auto image = document_.render(true);
    if (size) {
      *size = image.size();
    }
    return image;
  }

 private:
  const EditorDocument& document_;
};

bool presetDelay(int delay) { return delay == 0 || delay == 3000 || delay == 5000 || delay == 10000; }

}  // namespace

int WindowPickerModel::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : rows_.size(); }

QVariant WindowPickerModel::data(const QModelIndex& index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid)) {
    return {};
  }
  const auto& row = rows_[index.row()];
  switch (role) {
    case WindowId:
      return row.window.id;
    case Title:
      return row.window.title;
    case AppName:
      return row.appName;
    case AppIcon:
      return row.appIcon;
    default:
      return {};
  }
}

QHash<int, QByteArray> WindowPickerModel::roleNames() const {
  return {{WindowId, "windowId"}, {Title, "title"}, {AppName, "appName"}, {AppIcon, "appIcon"}};
}

int WindowPickerModel::rowForId(const QString& id) const {
  const auto row = std::ranges::lower_bound(rows_, id, {}, [](const Row& row) { return row.window.id; });
  return row != rows_.end() && row->window.id == id ? row - rows_.begin() : -1;
}

void WindowPickerModel::reconcile(const QList<CaptureWindow>& windows) {
  // CaptureSession supplies windows in ID order. Merge in that order to keep surviving rows in place.
  int index = 0;
  for (const auto& window : windows) {
    while (index < rows_.size() && rows_[index].window.id < window.id) {
      beginRemoveRows({}, index, index);
      rows_.removeAt(index);
      endRemoveRows();
    }
    if (index == rows_.size() || rows_[index].window.id != window.id) {
      const auto [name, icon] = applicationMetadata(window.appId);
      beginInsertRows({}, index, index);
      rows_.insert(index, Row{window, name, icon});
      endInsertRows();
    } else {
      auto& row = rows_[index];
      QList<int> roles;
      if (row.window.title != window.title) {
        row.window.title = window.title;
        roles.append(Title);
      }
      if (row.window.appId != window.appId) {
        row.window.appId = window.appId;
        const auto [name, icon] = applicationMetadata(window.appId);
        if (row.appName != name) {
          row.appName = name;
          roles.append(AppName);
        }
        if (row.appIcon != icon) {
          row.appIcon = icon;
          roles.append(AppIcon);
        }
      }
      if (!roles.isEmpty()) {
        emit dataChanged(this->index(index), this->index(index), roles);
      }
    }
    ++index;
  }
  if (index < rows_.size()) {
    beginRemoveRows({}, index, rows_.size() - 1);
    rows_.remove(index, rows_.size() - index);
    endRemoveRows();
  }
}

void WindowPickerFilter::setQuery(const QString& query) {
  const auto trimmed = query.trimmed();
  if (query_ != trimmed) {
    beginFilterChange();
    query_ = trimmed;
    endFilterChange(Direction::Rows);
  }
}

bool WindowPickerFilter::filterAcceptsRow(int row, const QModelIndex& parent) const {
  const auto index = sourceModel()->index(row, 0, parent);
  return query_.isEmpty() || index.data(WindowPickerModel::Title).toString().contains(query_, Qt::CaseInsensitive) ||
         index.data(WindowPickerModel::AppName).toString().contains(query_, Qt::CaseInsensitive);
}

class EditorExport final : public QThread {
 public:
  EditorExport(QString path, QImage snapshot, quint64 stateId)
      : path(std::move(path)), snapshot(std::move(snapshot)), stateId(stateId) {}

  // Only Copy has an empty path. A canceled Save never starts a worker.
  const QString path;
  const QImage snapshot;
  const quint64 stateId;
  QString error;

 private:
  void run() override { error = path.isEmpty() ? copyPng(snapshot) : savePng(path, snapshot); }
};

Workflow::Workflow(Options options)
    : options_(std::move(options)), config_(loadConfig()), launcher_(!options_.target && !options_.list) {
  filteredWindows_.setSourceModel(&windows_);
  const QSettings state(statePath("editor.ini"), QSettings::IniFormat);
  toolSettingsVisible_ = state.value("tool_settings_visible", true).toBool();
  connect(&document_, &EditorDocument::toolDefaultChanged, this, saveToolDefault);
}

Workflow::~Workflow() {
  if (export_) {
    export_->wait();
  }
  cancelColorPick();
}

bool Workflow::loadUi() {
  if (engine_) {
    return window_ != nullptr;
  }
  engine_ = std::make_unique<QQmlApplicationEngine>();
  engine_->setInitialProperties({{QStringLiteral("workflow"), QVariant::fromValue(static_cast<QObject*>(this))}});
  engine_->addImageProvider(QStringLiteral("window-icon"), new WindowIcon);
  engine_->addImageProvider(QStringLiteral("capture"), new EditorImage(document_));
  engine_->load(QUrl(QStringLiteral("qrc:/screenshot/Launcher.qml")));
  const auto roots = engine_->rootObjects();
  if (!roots.isEmpty()) {
    window_ = qobject_cast<QWindow*>(roots.front());
  }
  if (window_) {
    pickerWindow_ = window_->findChild<QWindow*>(QStringLiteral("window-picker"));
    if (pickerWindow_) {
      pickerWindow_->installEventFilter(this);
    }
  } else {
    exitWithError(QStringLiteral("Could not load the screenshot interface."));
  }
  return window_ != nullptr;
}

bool Workflow::eventFilter(QObject* watched, QEvent* event) {
  if (watched == pickerWindow_ && !pickerWindow_->property("pickerHoverEnabled").toBool()) {
    switch (event->type()) {
      case QEvent::Enter:
        pickerEntryPosition_ = static_cast<QEnterEvent*>(event)->position();
        break;
      case QEvent::MouseMove:
        if (!pickerEntryPosition_ || static_cast<QMouseEvent*>(event)->position() != *pickerEntryPosition_) {
          pickerWindow_->setProperty("pickerHoverEnabled", true);
        }
        break;
      case QEvent::MouseButtonPress:
        if (QRectF(QPointF(), pickerWindow_->size()).contains(static_cast<QMouseEvent*>(event)->position())) {
          pickerWindow_->setProperty("pickerHoverEnabled", true);
        }
        break;
      default:
        break;
    }
  }
  return QObject::eventFilter(watched, event);
}

void Workflow::start() {
  if (launcher_) {
    loadPreferences();
    if (!loadUi()) {
      return;
    }
    setPage(QStringLiteral("launcher"));
  }
  connect(&session_, &CaptureSession::windowsChanged, this, [this] {
    if (page_ == "picker") {
      refreshPicker();
    }
  });
  connect(&session_, &CaptureSession::discovered, this, [this] {
    ready_ = true;
    if (options_.list) {
      QJsonArray supported;
      for (auto mode : captureTargets) {
        if (session_.capabilities().supports(mode)) {
          supported.append(targetName(mode));
        }
      }
      QTextStream(stdout) << QJsonDocument(supported).toJson(QJsonDocument::Compact) << Qt::endl;
      QCoreApplication::exit(0);
      return;
    }
    if (launcher_) {
      restoreTarget();
      return;
    }

    if (options_.decorations && !decorationsAvailable()) {
      failed(QStringLiteral("This compositor does not support --include-decorations."));
      return;
    }
    const auto reason = session_.capabilities().reason(*options_.target);
    if (!reason.isEmpty()) {
      failed(reason);
      return;
    }
    startCapture();
  });
  session_.discover();
}

QVariantList Workflow::modes() const {
  QVariantList modes;
  for (auto mode : {CaptureTarget::Area, CaptureTarget::Window, CaptureTarget::Screen}) {
    modes.append(QVariantMap{{"name", targetName(mode)},
                             {"available", ready_ && session_.capabilities().supports(mode)},
                             {"reason", ready_ ? session_.capabilities().reason(mode) : QString()}});
  }
  return modes;
}

QString Workflow::target() const { return options_.target ? targetName(*options_.target) : QString(); }

void Workflow::loadPreferences() {
  const QSettings settings(statePath("launcher.ini"), QSettings::IniFormat);
  savedTarget_ = settings.value("target").toString();
  bool validDelay = false;
  const int delay = settings.value("delayMs").toInt(&validDelay);
  options_.delayMs = validDelay && presetDelay(delay) ? delay : 0;
  options_.cursor =
      settings.value("includeCursor").toString() == "true" ? CursorPolicy::Include : CursorPolicy::Exclude;
  options_.decorations = settings.value("includeDecorations", false).toBool();
  options_.editor = settings.value("openEditor", false).toBool();
  emit preferencesChanged();
}

void Workflow::restoreTarget() {
  options_.target.reset();
  for (auto mode : launcherTargets) {
    if (!session_.capabilities().supports(mode)) {
      continue;
    }
    if (!options_.target || targetName(mode) == savedTarget_) {
      options_.target = mode;
    }
  }
  if (options_.target && target() != savedTarget_) {
    savedTarget_ = target();
    savePreference("target", savedTarget_);
  }
  emit modesChanged();
}

void Workflow::setDelayMs(int delay) {
  if (!launcher_ || delay == options_.delayMs || !presetDelay(delay)) {
    return;
  }
  options_.delayMs = delay;
  savePreference("delayMs", delay);
  emit preferencesChanged();
}

void Workflow::setIncludeDecorations(bool include) {
  if (!launcher_ || !decorationsAvailable() || options_.target != CaptureTarget::Window ||
      include == includeDecorations()) {
    return;
  }
  options_.decorations = include;
  savePreference("includeDecorations", include);
  emit preferencesChanged();
}

void Workflow::setIncludeCursor(bool include) {
  if (!launcher_ || include == includeCursor()) {
    return;
  }
  options_.cursor = include ? CursorPolicy::Include : CursorPolicy::Exclude;
  savePreference("includeCursor", include);
  emit preferencesChanged();
}

void Workflow::setOpenEditor(bool open) {
  if (launcher_ && open != options_.editor) {
    options_.editor = open;
    savePreference("openEditor", open);
    emit preferencesChanged();
  }
}

void Workflow::selectMode(const QString& name) {
  if (!ready_ || busy_ || page_ != "launcher") {
    return;
  }
  for (auto mode : launcherTargets) {
    if (targetName(mode) == name && options_.target != mode && session_.capabilities().supports(mode)) {
      options_.target = mode;
      savedTarget_ = name;
      savePreference("target", name);
      emit modesChanged();
      break;
    }
  }
}

void Workflow::startCapture() {
  if (!ready_ || busy_ || choosingPath_ || !options_.target || !session_.capabilities().supports(*options_.target)) {
    return;
  }
  busy_ = true;
  setMessage({});
  if (*options_.target == CaptureTarget::Window) {
    if (loadUi()) {
      pickerEntryPosition_.reset();
      setSelectedWindow({});
      setWindowSearch({});
      refreshPicker();
      setPage(QStringLiteral("picker"));
    }
  } else if (launcher_) {
    captureAfterHide();
  } else {
    capture({});
  }
}

QList<CaptureWindow> Workflow::pickableWindows() const {
  auto windows = session_.windows();
  auto appId = QGuiApplication::desktopFileName();
  if (appId.isEmpty()) {
    appId = QFileInfo(QCoreApplication::applicationFilePath()).baseName();
  }
  windows.removeIf([&](const CaptureWindow& window) { return window.appId == appId; });
  return windows;
}

void Workflow::refreshPicker() {
  const int previousCount = windows_.rowCount();
  windows_.reconcile(pickableWindows());
  validateSelection();
  if (previousCount != windows_.rowCount()) {
    emit unfilteredWindowCountChanged();
  }
}

void Workflow::setWindowSearch(const QString& search) {
  if (windowSearch_ != search) {
    windowSearch_ = search;
    filteredWindows_.setQuery(search);
    // Only a search edit should choose a new target. Live updates retain the selected ID.
    const auto first = filteredWindows_.index(0, 0);
    setSelectedWindow(search.trimmed().isEmpty() ? QString() : first.data(WindowPickerModel::WindowId).toString());
    emit windowSearchChanged();
  }
}

int Workflow::visibleWindowRow(const QString& id) const {
  return filteredWindows_.mapFromSource(windows_.index(windows_.rowForId(id))).row();
}

void Workflow::validateSelection() {
  if (!selectedWindow_.isEmpty() && selectedWindowRow() < 0) {
    setSelectedWindow({});
  }
}

void Workflow::setSelectedWindow(const QString& id) {
  if (selectedWindow_ != id) {
    selectedWindow_ = id;
    emit selectionChanged();
  }
}

void Workflow::selectWindow(const QString& id) {
  if (page_ == "picker" && visibleWindowRow(id) >= 0) {
    setSelectedWindow(id);
  }
}

void Workflow::moveSelection(int offset) {
  const int count = filteredWindows_.rowCount();
  if (page_ == "picker" && count > 0 && offset != 0) {
    const int current = selectedWindowRow();
    const int row = current < 0 ? (offset > 0 ? 0 : count - 1) : std::clamp(current + offset, 0, count - 1);
    selectWindow(filteredWindows_.index(row, 0).data(WindowPickerModel::WindowId).toString());
  }
}

void Workflow::confirmWindow() {
  if (page_ == "picker" && selectedWindowRow() >= 0 && session_.containsWindow(selectedWindow_)) {
    captureAfterHide(selectedWindow_);
  }
}

void Workflow::cancelPicker() {
  if (page_ == "picker") {
    canceled();
  }
}

void Workflow::captureAfterHide(const QString& id) {
  auto* confirmingWindow = id.isEmpty() ? window_ : pickerWindow_;
  const QPointer<QScreen> output = confirmingWindow ? confirmingWindow->screen() : nullptr;
  const auto hide = [this, id, output] {
    setPage({});
    CaptureSession::afterHide(this, [this, id, output](bool synced) {
      if (synced) {
        capture(id, output);
      } else {
        failed(QStringLiteral("The compositor did not acknowledge hiding the capture window."));
      }
    });
  };
  // The desktop grab includes Hyprland's closing snapshot even after the surface has unmapped.
  // A window-ID capture reads the selected surface directly.
  if (id.isEmpty() && session_.capabilities().focus == FocusLookup::Hyprland) {
    suppressHyprlandCloseAnimation(this, [this, hide](bool suppressed) {
      if (suppressed) {
        hide();
      } else {
        failed(QStringLiteral("Could not disable the screenshot window's closing animation in Hyprland."));
      }
    });
  } else {
    hide();
  }
}

void Workflow::capture(const QString& id, CountdownOutput output) {
  if (*options_.target == CaptureTarget::Window) {
    acquisition_ = session_.windowAcquisition(id, options_.decorations && decorationsAvailable());
  } else if (*options_.target == CaptureTarget::ActiveWindow &&
             session_.capabilities().focus == FocusLookup::HoloNight) {
    acquisition_ = session_.activeWindowAcquisition(options_.decorations);
  } else {
    acquisition_ = std::make_unique<GrimAcquisition>(session_, *options_.target);
  }
  // Area still needs the original Grim provider for its post-selection layout check.
  auto* provider = acquisition_.get();
  if (!options_.noCountdown && options_.delayMs >= Countdown::minimumDelay) {
    const auto target = *options_.target;
    countdown_ =
        std::make_unique<Countdown>(*acquisition_, target == CaptureTarget::Screen || target == CaptureTarget::Area);
    countdown_->begin(options_.delayMs, output, window_);
    provider = countdown_.get();
  }
  controller_ =
      std::make_unique<CaptureController>(*provider, std::chrono::milliseconds(options_.delayMs), options_.cursor);
  connect(controller_.get(), &CaptureController::failed, this, &Workflow::failed, Qt::QueuedConnection);
  connect(controller_.get(), &CaptureController::captured, this, &Workflow::captured, Qt::QueuedConnection);
}

void Workflow::captured(const CaptureFrame& frame) {
  if (*options_.target != CaptureTarget::Area) {
    handleResult(frame.image());
    return;
  }

  const auto mode = !launcher_ && options_.path.isEmpty() && !options_.editor ? RegionOverlay::Mode::SelectionWithEditor
                                                                              : RegionOverlay::Mode::SelectionOnly;
  overlay_ = std::make_unique<RegionOverlay>(frame, static_cast<GrimAcquisition&>(*acquisition_), mode);
  connect(overlay_.get(), &RegionOverlay::failed, this, &Workflow::failed, Qt::QueuedConnection);
  connect(overlay_.get(), &RegionOverlay::canceled, this, &Workflow::canceled, Qt::QueuedConnection);
  connect(
      overlay_.get(), &RegionOverlay::selected, this,
      [this](RegionOverlay::Action action, const QImage& crop) {
        handleResult(crop, action == RegionOverlay::Action::OpenEditor);
      },
      Qt::QueuedConnection);
  overlay_->open();
}

void Workflow::handleResult(const QImage& image, bool openEditorForCapture) {
  if (openEditorForCapture || options_.editor) {
    releaseCapture();
    document_.reset(image, config_.annotations, loadToolDefaults());
    if (loadUi()) {
      setPage(QStringLiteral("editor"));
    }
    return;
  }

  const auto error = options_.path.isEmpty() ? copyPng(image) : savePng(options_.path, image);
  if (!error.isEmpty()) {
    failed(error);
    return;
  }
  releaseCapture();
  if (launcher_) {
    notifyOutput(this, tr("Copied to clipboard."), {});
    if (!config_.closeAfterCopy) {
      setPage(QStringLiteral("launcher"));
      return;
    }
  }
  if (!launcher_ && options_.path.isEmpty()) {
    notifyOutput(this, tr("Copied to clipboard."), {}, [] { QCoreApplication::exit(0); });
    return;
  }
  QCoreApplication::exit(0);
}

void Workflow::releaseCapture() {
  overlay_.reset();
  controller_.reset();
  countdown_.reset();
  acquisition_.reset();
  setSelectedWindow({});
  busy_ = false;
}

void Workflow::failed(const QString& reason) {
  if (!launcher_) {
    exitWithError(reason);
    return;
  }
  releaseCapture();
  setMessage(reason);
  setPage(QStringLiteral("launcher"));
}

void Workflow::canceled() {
  if (!launcher_) {
    QCoreApplication::exit(2);
    return;
  }
  releaseCapture();
  if (page_ != "picker" && config_.closeOnRegionCancel) {
    QCoreApplication::exit(0);
    return;
  }
  setPage(QStringLiteral("launcher"));
}

void Workflow::closeWindow() {
  if (page_ == "picker") {
    QMetaObject::invokeMethod(this, &Workflow::cancelPicker, Qt::QueuedConnection);
  } else if (page_ == "editor") {
    if (choosingPath_) {
      return;
    }
    if (exporting() || editorDialogOpen_) {
      closePending_ = true;
      return;
    }
    if (document_.dirty() || document_.busy()) {
      emit editorCloseConfirmationRequested();
    } else {
      discardEditorChanges();
    }
  } else {
    QCoreApplication::exit(0);
  }
}

void Workflow::discardEditorChanges() {
  if (page_ != "editor" || exporting() || choosingPath_) {
    return;
  }
  if (launcher_) {
    setPage(QStringLiteral("launcher"));
    document_.reset({});
  } else {
    QCoreApplication::exit(0);
  }
}

void Workflow::setToolSettingsVisible(bool visible) {
  if (toolSettingsVisible_ == visible) {
    return;
  }
  toolSettingsVisible_ = visible;
  QSettings state(statePath("editor.ini"), QSettings::IniFormat);
  state.setValue("tool_settings_visible", visible);
  state.sync();
  if (state.status() != QSettings::NoError) {
    qWarning() << "Could not save editor sidebar visibility to" << state.fileName();
  }
  emit toolSettingsVisibleChanged();
}

void Workflow::showEditorWindow(QWindow* window) {
  QSettings settings(statePath("editor.ini"), QSettings::IniFormat);
  QSize size(settings.value("width").toInt(), settings.value("height").toInt());
  if (size.width() < window->minimumWidth() || size.height() < window->minimumHeight()) {
    size = QSize(1600, 900);
  }
  if (const auto* screen = window->screen()) {
    size = size.boundedTo(screen->availableGeometry().size());
  }
  window->resize(size.expandedTo(window->minimumSize()));
  if (settings.value("maximized", false).toBool()) {
    window->setWindowState(Qt::WindowMaximized);
  }
  window->setVisible(true);

  // Coalesce width and height changes and check the state after compositor-driven resizes.
  auto* geometrySave = new QTimer(window);
  geometrySave->setSingleShot(true);
  connect(window, &QWindow::widthChanged, geometrySave, qOverload<>(&QTimer::start));
  connect(window, &QWindow::heightChanged, geometrySave, qOverload<>(&QTimer::start));
  connect(window, &QWindow::windowStateChanged, geometrySave, qOverload<>(&QTimer::start));
  connect(geometrySave, &QTimer::timeout, window, [window] {
    QSettings state(statePath("editor.ini"), QSettings::IniFormat);
    if (window->windowState() == Qt::WindowNoState) {
      state.setValue("width", window->width());
      state.setValue("height", window->height());
      state.setValue("maximized", false);
    } else if (window->windowState() == Qt::WindowMaximized) {
      state.setValue("maximized", true);
    }
    state.sync();
    if (state.status() != QSettings::NoError) {
      qWarning() << "Could not save editor geometry to" << state.fileName();
    }
  });
}

void Workflow::setEditorDialogOpen(bool open) {
  editorDialogOpen_ = open;
  if (!open && !exporting() && std::exchange(closePending_, false)) {
    QMetaObject::invokeMethod(this, &Workflow::closeWindow, Qt::QueuedConnection);
  }
}

void Workflow::copy() {
  if (page_ == "editor" && !document_.busy() && !choosingPath_ && !exporting() && !editorDialogOpen_) {
    startExport({});
  }
}

bool Workflow::saving() const { return export_ && !export_->path.isEmpty(); }

void Workflow::startExport(const QString& path) {
  export_ = std::make_unique<EditorExport>(path, document_.render(), document_.stateId());
  connect(export_.get(), &QThread::finished, this, &Workflow::finishExport, Qt::QueuedConnection);
  export_->start();
  emit exportingChanged();
}

void Workflow::finishExport() {
  export_->wait();
  const bool copy = export_->path.isEmpty();
  const auto error = export_->error;
  if (error.isEmpty()) {
    if (!copy && !fixedSavePath()) {
      QSettings state(statePath("editor.ini"), QSettings::IniFormat);
      state.setValue("last_save_directory", QFileInfo(export_->path).absolutePath());
      state.sync();
      if (state.status() != QSettings::NoError) {
        qWarning() << "Could not save last screenshot directory to" << state.fileName();
      }
    }
    document_.markClean(export_->stateId);
  }
  export_.reset();
  const bool close = std::exchange(closePending_, false);
  emit exportingChanged();

  const bool dirty = document_.dirty();
  if (!error.isEmpty()) {
    notifyOutput(this, copy ? tr("Could not copy screenshot") : tr("Could not save screenshot"), error);
    return;
  }
  if (dirty) {
    notifyOutput(this, copy ? tr("Screenshot copied") : tr("Screenshot saved"),
                 copy ? tr("Changes made during copying are not included.")
                      : tr("Changes made during saving are not included."));
  } else {
    notifyOutput(this, copy ? tr("Copied to clipboard.") : tr("Screenshot saved."), {});
  }
  if (close) {
    closeWindow();
  } else if (!dirty && !document_.busy() && !editorDialogOpen_ &&
             (copy ? config_.closeAfterCopy : config_.closeAfterSave)) {
    QCoreApplication::exit(0);
  }
}

bool Workflow::subscribeColorPick(const QString& path) {
  return QDBusConnection::sessionBus().connect(portalService, path, portalRequest, QStringLiteral("Response"), this,
                                               colorPickResponseSlot());
}

void Workflow::clearColorPick() {
  if (!colorPickPending()) {
    return;
  }
  QDBusConnection::sessionBus().disconnect(portalService, colorPickPath_, portalRequest, QStringLiteral("Response"),
                                           this, colorPickResponseSlot());
  colorPickPath_.clear();
  emit colorPickPendingChanged();
}

void Workflow::pickScreenColor() {
  if (colorPickPending()) {
    return;
  }
  const auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    emit screenColorPickFailed();
    return;
  }

  const auto token = QStringLiteral("holonight_") + QUuid::createUuid().toString(QUuid::Id128);
  const auto sender = bus.baseService().mid(1).replace('.', '_');
  const auto path = portalDesktop + QStringLiteral("/request/") + sender + '/' + token;
  // Subscribe to the predicted path before dispatch, since the response can arrive immediately.
  if (!subscribeColorPick(path)) {
    emit screenColorPickFailed();
    return;
  }
  colorPickPath_ = path;
  auto call = QDBusMessage::createMethodCall(
      portalService, portalDesktop, QStringLiteral("org.freedesktop.portal.Screenshot"), QStringLiteral("PickColor"));
  // An empty parent identifier is valid when the application cannot export a window handle.
  call << QString() << QVariantMap{{QStringLiteral("handle_token"), token}};
  auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, path](QDBusPendingCallWatcher* finished) {
    const QDBusPendingReply<QDBusObjectPath> reply = *finished;
    finished->deleteLater();
    if (colorPickPath_ != path) {
      if (!reply.isError()) {
        closePortalRequest(reply.value().path());
      }
      return;
    }
    if (reply.isError()) {
      clearColorPick();
      emit screenColorPickFailed();
      return;
    }
    const auto handle = reply.value().path();
    if (handle != path) {
      clearColorPick();
      if (subscribeColorPick(handle)) {
        colorPickPath_ = handle;
        emit colorPickPendingChanged();
      } else {
        closePortalRequest(handle);
        emit screenColorPickFailed();
      }
    }
  });
  emit colorPickPendingChanged();
}

void Workflow::cancelColorPick() {
  if (colorPickPending()) {
    closePortalRequest(colorPickPath_);
    clearColorPick();
  }
}

void Workflow::colorPickResponse(uint response, const QVariantMap& results, const QDBusMessage& message) {
  if (message.path() != colorPickPath_) {
    return;
  }
  clearColorPick();
  if (response == 1) {
    return;
  }
  const auto color = results.value(QStringLiteral("color"));
  if (response == 0 && color.metaType() == QMetaType::fromType<QDBusArgument>()) {
    const auto argument = color.value<QDBusArgument>();
    if (argument.currentSignature() == QStringLiteral("(ddd)")) {
      std::array<double, 3> rgb{};
      argument.beginStructure();
      argument >> rgb[0] >> rgb[1] >> rgb[2];
      argument.endStructure();
      if (std::ranges::all_of(rgb, [](double value) { return value >= 0 && value <= 1; })) {
        emit screenColorPicked(QColor::fromRgbF(rgb[0], rgb[1], rgb[2]));
        return;
      }
    }
  }
  emit screenColorPickFailed();
}

void Workflow::save() {
  if (page_ != "editor" || document_.busy() || choosingPath_ || exporting() || editorDialogOpen_) {
    return;
  }
  const QScopedValueRollback choosing(choosingPath_, true);
  const auto path = options_.path.isEmpty() ? choosePngPath(saveDialogDirectory(config_.saveDirectory)) : options_.path;
  if (!path.isEmpty()) {
    startExport(path);
  }
}

void Workflow::setPage(const QString& page) {
  page_ = page;
  emit pageChanged();
}

void Workflow::setMessage(const QString& message) {
  message_ = message;
  emit messageChanged();
}

}  // namespace screenshot
