#include "capture_session.h"

#include "desktop_acquisition.h"
#include "wayland-ext-foreign-toplevel-list-v1-client-protocol.h"
#include "wayland-ext-image-capture-source-v1-client-protocol.h"
#include "wayland-ext-image-copy-capture-v1-client-protocol.h"
#include "wayland-holonight-window-capture-v1-client-protocol.h"
#include "wayland-holonight-workspace-membership-v1-client-protocol.h"
#include "wayland-wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"
#include "wayland_display_p.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QTransform>
#include <QtEndian>
#include <QtGui/qguiapplication_platform.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <map>
#include <memory>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>
#include <wayland-client.h>

namespace screenshot {
namespace {

constexpr auto toplevelSource = "ext_foreign_toplevel_image_capture_source_manager_v1";
constexpr auto copyManager = "ext_image_copy_capture_manager_v1";

wl_display* qtDisplay() {
  auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
  auto* native = app ? app->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
  return native ? native->display() : nullptr;
}

struct HelperCapabilities {
  bool grim = false;
  bool grimToplevel = false;
  bool hyprctl = false;
  bool swaymsg = false;
  bool wlrRandr = false;
};

QByteArray readFile(const QString& path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool privateDirectory(const QByteArray& path) {
  struct stat info{};
  return lstat(path.constData(), &info) == 0 && S_ISDIR(info.st_mode) && info.st_uid == geteuid() &&
         (info.st_mode & 0777) == 0700;
}

QString helperCachePath(int fd) {
  const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
  if (fd < 0 || !QDir::isAbsolutePath(runtime) || !privateDirectory(QFile::encodeName(QDir::cleanPath(runtime)))) {
    return {};
  }

  sockaddr_un socketAddress{};
  socklen_t addressLength = sizeof(socketAddress);
  ucred peer{};
  socklen_t peerLength = sizeof(peer);
  if (getpeername(fd, reinterpret_cast<sockaddr*>(&socketAddress), &addressLength) != 0 ||
      socketAddress.sun_family != AF_UNIX || socketAddress.sun_path[0] != '/' ||
      getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &peerLength) != 0 || peerLength != sizeof(peer) || peer.pid <= 0) {
    return {};
  }

  struct stat socketInfo{};
  const QByteArray socketPath(socketAddress.sun_path, strnlen(socketAddress.sun_path, sizeof(socketAddress.sun_path)));
  if (stat(socketPath.constData(), &socketInfo) != 0 || !S_ISSOCK(socketInfo.st_mode)) {
    return {};
  }

  const auto boot = readFile("/proc/sys/kernel/random/boot_id").trimmed();
  const auto process = readFile(QStringLiteral("/proc/%1/stat").arg(peer.pid));
  const auto endOfName = process.lastIndexOf(')');
  // After the command name, field 3 (process state) starts the remaining fields.
  const auto fields = endOfName < 0 ? QList<QByteArray>{} : process.mid(endOfName + 2).split(' ');
  const auto startTime = fields.value(19);
  if (boot.isEmpty() || startTime.isEmpty()) {
    return {};
  }

  const auto searchPath = qEnvironmentVariable("PATH");
  QJsonArray key{1,
                 QString::fromLatin1(boot),
                 qEnvironmentVariable("XDG_SESSION_ID"),
                 QFile::decodeName(socketPath),
                 QString::number(socketInfo.st_dev),
                 QString::number(socketInfo.st_ino),
                 QString::number(peer.pid),
                 QString::fromLatin1(startTime),
                 searchPath};
  // Relative entries are interpreted in the launcher's working directory.
  const auto entries = searchPath.split(u':');
  for (const auto& entry : entries) {
    if (QDir::isRelativePath(entry)) {
      key.append(QDir::currentPath());
      break;
    }
  }
  const auto hash =
      QCryptographicHash::hash(QJsonDocument(key).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex();
  const auto directory = QDir(runtime).filePath("holonight-screenshot");
  const auto encodedDirectory = QFile::encodeName(directory);
  if ((mkdir(encodedDirectory.constData(), 0700) != 0 && errno != EEXIST) || !privateDirectory(encodedDirectory)) {
    return {};
  }
  return QDir(directory).filePath(QStringLiteral("helpers-%1.json").arg(QString::fromLatin1(hash)));
}

class HelperDiscovery final : public QObject {
 public:
  HelperDiscovery(int displayFd, std::function<void(HelperCapabilities)> done)
      : displayFd_(displayFd), done_(std::move(done)) {}

  ~HelperDiscovery() override {
    if (probe_.state() != QProcess::NotRunning) {
      probe_.disconnect(this);
      probe_.kill();
      probe_.waitForFinished(-1);
    }
  }

  void start() {
    if (QThread::currentThread()->isInterruptionRequested()) {
      return;
    }
    cachePath_ = helperCachePath(displayFd_);
    if (!cachePath_.isEmpty()) {
      lock_ = std::make_unique<QLockFile>(cachePath_ + ".lock");
      if (!lock_->tryLock(2300)) {
        cachePath_.clear();
        lock_.reset();
      } else if (loadCache()) {
        finish();
        return;
      }
    }
    const auto grim = QStandardPaths::findExecutable(QStringLiteral("grim"));
    helpers_.grim = !grim.isEmpty();
    helpers_.hyprctl = installed(QStringLiteral("hyprctl"));
    helpers_.swaymsg = installed(QStringLiteral("swaymsg"));
    helpers_.wlrRandr = installed(QStringLiteral("wlr-randr"));
    if (!helpers_.grim) {
      saveCache();
      finish();
      return;
    }

    probe_.setProcessChannelMode(QProcess::MergedChannels);
    connect(&probe_, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
      static const QRegularExpression option(QStringLiteral(R"((?:^|\n)\s*-T(?:\s|,|$))"));
      helpers_.grimToplevel =
          status == QProcess::NormalExit && option.match(QString::fromLocal8Bit(probe_.readAll())).hasMatch();
      if (status == QProcess::NormalExit && !timedOut_ && exitCode == 0) {
        saveCache();
      }
      finish();
    });
    connect(&probe_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
      if (error == QProcess::FailedToStart) {
        finish();
      }
    });
    QTimer::singleShot(2000, Qt::PreciseTimer, this, [this] {
      timedOut_ = true;
      probe_.kill();
    });
    probe_.start(grim, {QStringLiteral("-h")}, QIODevice::ReadOnly);
  }

 private:
  static bool installed(const QString& helper) { return !QStandardPaths::findExecutable(helper).isEmpty(); }

  bool loadCache() {
    const auto data = QJsonDocument::fromJson(readFile(cachePath_)).array();
    if (data.size() != 5 || !std::ranges::all_of(data, [](const auto& value) { return value.isBool(); }) ||
        (data.at(1).toBool() && !data.at(0).toBool())) {
      return false;
    }
    helpers_ = {data.at(0).toBool(), data.at(1).toBool(), data.at(2).toBool(), data.at(3).toBool(),
                data.at(4).toBool()};
    return true;
  }

  void saveCache() const {
    if (cachePath_.isEmpty()) {
      return;
    }
    QSaveFile file(cachePath_);
    const auto data = QJsonDocument(QJsonArray{helpers_.grim, helpers_.grimToplevel, helpers_.hyprctl, helpers_.swaymsg,
                                               helpers_.wlrRandr})
                          .toJson(QJsonDocument::Compact);
    if (file.open(QIODevice::WriteOnly) && file.write(data) == data.size()) {
      file.commit();
    }
  }

  void finish() {
    lock_.reset();
    if (!QThread::currentThread()->isInterruptionRequested()) {
      done_(helpers_);
    }
    QThread::currentThread()->quit();
  }

  int displayFd_;
  QString cachePath_;
  std::unique_ptr<QLockFile> lock_;
  bool timedOut_ = false;
  std::function<void(HelperCapabilities)> done_;
  HelperCapabilities helpers_;
  QProcess probe_{this};
};

class DisplaySync final : public QObject {
 public:
  DisplaySync(wl_display* display, QObject* parent, std::function<void(bool)> done)
      : QObject(parent), done_(std::move(done)), callback_(wl_display_sync(display)) {
    static const wl_callback_listener listener{
        [](void* data, wl_callback*, uint32_t) { static_cast<DisplaySync*>(data)->finish(true); }};
    if (callback_) {
      wl_callback_add_listener(callback_, &listener, this);
      QTimer::singleShot(2000, this, [this] { finish(false); });
    } else {
      QTimer::singleShot(0, this, [this] { finish(false); });
    }
  }

  ~DisplaySync() override {
    if (callback_) {
      wl_callback_destroy(callback_);
    }
  }

 private:
  void finish(bool ok) {
    if (!done_) {
      return;
    }
    if (callback_) {
      wl_callback_destroy(callback_);
      callback_ = nullptr;
    }
    deleteLater();
    std::exchange(done_, {})(ok);
  }

  std::function<void(bool)> done_;
  wl_callback* callback_;
};

// Bind only at timer expiry. The first sync collects handles, the second
// commits the identifier observations requested for those handles.
class FocusSnapshot final {
 public:
  FocusSnapshot(zwlr_foreign_toplevel_manager_v1* manager, holonight_workspace_membership_v1* membership)
      : manager_(manager), membership_(membership) {
    static const zwlr_foreign_toplevel_manager_v1_listener listener{
        .toplevel = [](void* data, auto*, auto* handle) { static_cast<FocusSnapshot*>(data)->observe(handle); },
        .finished = [](void* data, auto*) { static_cast<FocusSnapshot*>(data)->finished_ = true; }};
    zwlr_foreign_toplevel_manager_v1_add_listener(manager_, &listener, this);
  }

  ~FocusSnapshot() {
    for (auto& [handle, row] : rows_) {
      holonight_workspace_observation_v1_destroy(row.observation);
      zwlr_foreign_toplevel_handle_v1_destroy(handle);
    }
    zwlr_foreign_toplevel_manager_v1_destroy(manager_);
    holonight_workspace_membership_v1_destroy(membership_);
  }

  QString identifier() const {
    if (finished_) {
      return {};
    }
    const Row* active = nullptr;
    for (const auto& [handle, row] : rows_) {
      if (row.closed) {
        continue;
      }
      if (!row.committed || row.dirty || (row.active && active)) {
        return {};
      }
      if (row.active) {
        active = &row;
      }
    }
    return active ? active->id : QString();
  }

 private:
  struct Row {
    holonight_workspace_observation_v1* observation;
    QString id, pending;
    bool active = false, pendingActive = false, committed = false, dirty = true, closed = false;
  };

  void observe(zwlr_foreign_toplevel_handle_v1* handle) {
    auto& row = rows_[handle];
    static const zwlr_foreign_toplevel_handle_v1_listener listener{
        .title = [](void*, auto*, const char*) {},
        .app_id = [](void*, auto*, const char*) {},
        .output_enter = [](void*, auto*, wl_output*) {},
        .output_leave = [](void*, auto*, wl_output*) {},
        .state =
            [](void* data, auto*, wl_array* states) {
              auto& row = *static_cast<Row*>(data);
              row.dirty = true;
              row.pendingActive = false;
              const auto* values = static_cast<const uint32_t*>(states->data);
              for (size_t i = 0; i < states->size / sizeof(uint32_t); ++i) {
                row.pendingActive |= values[i] == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED;
              }
            },
        .done =
            [](void* data, auto*) {
              auto& row = *static_cast<Row*>(data);
              row.active = row.pendingActive;
              row.dirty = false;
            },
        .closed = [](void* data, auto*) { static_cast<Row*>(data)->closed = true; },
        .parent = [](void*, auto*, zwlr_foreign_toplevel_handle_v1*) {}};
    zwlr_foreign_toplevel_handle_v1_add_listener(handle, &listener, &row);
    row.observation = holonight_workspace_membership_v1_observe(membership_, handle);
    static const holonight_workspace_observation_v1_listener observation{
        .assignment =
            [](void* data, auto*, const char*, uint32_t) {
              auto& row = *static_cast<Row*>(data);
              row.committed = false;
              row.pending.clear();
            },
        .done =
            [](void* data, auto*) {
              auto& row = *static_cast<Row*>(data);
              row.id = row.pending;
              row.committed = true;
            },
        .closed = [](void* data, auto*) { static_cast<Row*>(data)->closed = true; },
        .capture_identifier = [](void* data, auto*,
                                 const char* id) { static_cast<Row*>(data)->pending = QString::fromUtf8(id); },
        .move_rejected = nullptr,
        .placed = nullptr,
        .placement_rejected = nullptr};
    holonight_workspace_observation_v1_add_listener(row.observation, &observation, &row);
  }

  zwlr_foreign_toplevel_manager_v1* manager_;
  holonight_workspace_membership_v1* membership_;
  std::map<zwlr_foreign_toplevel_handle_v1*, Row> rows_;
  bool finished_ = false;
};

class LayerShellMonitor final : public QObject {
 public:
  LayerShellMonitor(wl_display* display, QObject* context, std::function<void(bool)> discovered,
                    std::function<void()> removed)
      : QObject(context), registry_(wl_display_get_registry(display)), removed_(std::move(removed)) {
    static const wl_registry_listener listener{
        .global =
            [](void* data, wl_registry*, uint32_t name, const char* interface, uint32_t) {
              if (QByteArrayView(interface) == "zwlr_layer_shell_v1") {
                static_cast<LayerShellMonitor*>(data)->globals_.insert(name);
              }
            },
        .global_remove =
            [](void* data, wl_registry*, uint32_t name) {
              auto& self = *static_cast<LayerShellMonitor*>(data);
              const bool removed = self.globals_.remove(name);
              if (removed && self.ready_) {
                const auto notify = self.removed_;
                notify();
              }
            }};
    if (!registry_) {
      QTimer::singleShot(0, this, [discovered = std::move(discovered)] { discovered(false); });
      return;
    }
    wl_registry_add_listener(registry_, &listener, this);
    new DisplaySync(display, this, [this, discovered = std::move(discovered)](bool synced) {
      ready_ = synced && !globals_.isEmpty();
      discovered(ready_);
    });
    wl_display_flush(display);
  }

  ~LayerShellMonitor() override {
    if (registry_) {
      wl_registry_destroy(registry_);
    }
  }

 private:
  wl_registry* registry_;
  std::function<void()> removed_;
  QSet<uint32_t> globals_;
  bool ready_ = false;
};

}  // namespace

void watchLayerShell(QObject* context, std::function<void(bool)> discovered, std::function<void()> removed) {
  if (auto* display = qtDisplay()) {
    new LayerShellMonitor(display, context, std::move(discovered), std::move(removed));
  } else {
    QTimer::singleShot(0, context, [discovered = std::move(discovered)] { discovered(false); });
  }
}

QString targetName(CaptureTarget target) {
  switch (target) {
    case CaptureTarget::Screen:
      return QStringLiteral("screen");
    case CaptureTarget::Area:
      return QStringLiteral("area");
    case CaptureTarget::Window:
      return QStringLiteral("window");
    case CaptureTarget::ActiveWindow:
      return QStringLiteral("active-window");
  }
  Q_UNREACHABLE();
}

struct CaptureSession::State {
  explicit State(CaptureSession& owner) : owner(owner) {
    capabilities.unavailable.fill(QStringLiteral("Checking availability…"));
  }
  State(const State&) = delete;
  State& operator=(const State&) = delete;

  ~State() {
    helperThread.requestInterruption();
    helperThread.quit();
    helperThread.wait();
    delete syncContext;
    delete read;
    delete write;
    clearWindows();
    if (list) {
      ext_foreign_toplevel_list_v1_destroy(list);
    }
    if (shm) {
      wl_shm_destroy(shm);
    }
    if (registry) {
      wl_registry_destroy(registry);
    }
    if (ownsDisplay && display) {
      wl_display_disconnect(display);
    }
  }

  struct Window {
    State& state;
    CaptureWindow pending;
    CaptureWindow published;
  };

  void clearWindows() {
    for (const auto& [handle, window] : toplevels) {
      ext_foreign_toplevel_handle_v1_destroy(handle);
    }
    toplevels.clear();
  }

  bool has(const QByteArray& name) const { return std::ranges::find(globals, name) != globals.end(); }

  void publish() {
    if (!registryReady || !helperReady || published) {
      return;
    }
    published = true;
    const auto desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':');
    const auto desktopIs = [&](const QString& name) { return desktops.contains(name, Qt::CaseInsensitive); };
    const bool labwc = desktopIs("labwc");
    const bool swayDesktop = desktopIs("sway");
    const bool hypr = !labwc && (desktopIs("Hyprland") ||
                                 (!swayDesktop && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")));
    const bool sway = swayDesktop || !qEnvironmentVariableIsEmpty("SWAYSOCK");
    capabilities.wlrLayout = !hypr && (has("zwlr_output_manager_v1") || sway || labwc);

    if (has("holonight_workspace_membership_v1") && has("zwlr_foreign_toplevel_manager_v1")) {
      capabilities.focus = FocusLookup::HoloNight;
      capabilities.wlrLayout = true;
    } else if (hypr && helpers.hyprctl) {
      capabilities.focus = FocusLookup::Hyprland;
    } else if (!hypr && !labwc && sway && helpers.swaymsg) {
      capabilities.focus = FocusLookup::Sway;
    }

    capabilities.desktopSnapshot = has("holonight_desktop_capture_manager_v1") && has(copyManager) && shm;
    QString screen;
    QString active;
    if (!connectionError.isEmpty()) {
      screen = active = connectionError;
    } else if (!helpers.grim && !capabilities.desktopSnapshot) {
      screen = active = QStringLiteral("grim is required.");
    } else {
      if (!capabilities.desktopSnapshot && !has("zwlr_screencopy_manager_v1") &&
          !(has(copyManager) && has("ext_output_image_capture_source_manager_v1"))) {
        screen = QStringLiteral("The compositor does not provide output capture.");
      } else if (capabilities.wlrLayout && !has("zwlr_output_manager_v1")) {
        screen = QStringLiteral("The compositor does not provide output layout.");
      } else if (!(capabilities.wlrLayout ? helpers.wlrRandr : helpers.hyprctl)) {
        screen =
            capabilities.wlrLayout ? QStringLiteral("wlr-randr is required.") : QStringLiteral("hyprctl is required.");
      }
      if (!list || !has(toplevelSource) || !has(copyManager)) {
        active = QStringLiteral("The compositor does not provide window capture.");
      } else if (!helpers.grimToplevel) {
        active = QStringLiteral("grim with -T support is required.");
      }
    }

    const auto area = screen.isEmpty() && !has("zwlr_layer_shell_v1")
                          ? QStringLiteral("The compositor does not provide the region overlay protocol.")
                          : screen;
    QString window = connectionError;
    if (window.isEmpty() && (!list || !has(toplevelSource) || !has(copyManager) || !has(wl_shm_interface.name))) {
      window = QStringLiteral("The compositor does not provide window capture.");
    }
    capabilities.decorations = window.isEmpty() && has("holonight_window_capture_manager_v1");
    if (capabilities.focus == FocusLookup::HoloNight) {
      active = window;
    }
    if (active.isEmpty() && capabilities.focus == FocusLookup::None) {
      active = QStringLiteral("Active window lookup is unavailable in this session.");
    }
    capabilities.unavailable = {screen, area, window, active};
    emit owner.discovered();
  }

  void flush() {
    if (wl_display_flush(display) >= 0) {
      if (write) {
        write->setEnabled(false);
      }
    } else if (write && errno == EAGAIN) {
      write->setEnabled(true);
    }
  }

  void connectionFailed(const QString& error) {
    if (read) {
      read->setEnabled(false);
      write->setEnabled(false);
    }
    connectionError = error;
    registryReady = true;
    clearWindows();
    emit owner.windowsChanged();
    publish();
  }

  void bind(uint32_t name) {
    list = static_cast<ext_foreign_toplevel_list_v1*>(
        wl_registry_bind(registry, name, &ext_foreign_toplevel_list_v1_interface, 1));
    static const ext_foreign_toplevel_list_v1_listener listener{
        .toplevel = [](void* data, ext_foreign_toplevel_list_v1*,
                       ext_foreign_toplevel_handle_v1* handle) { static_cast<State*>(data)->addWindow(handle); },
        .finished =
            [](void* data, ext_foreign_toplevel_list_v1*) {
              auto& self = *static_cast<State*>(data);
              self.clearWindows();
              ext_foreign_toplevel_list_v1_destroy(std::exchange(self.list, nullptr));
              emit self.owner.windowsChanged();
            }};
    ext_foreign_toplevel_list_v1_add_listener(list, &listener, this);
  }

  void addWindow(ext_foreign_toplevel_handle_v1* handle) {
    auto& window = toplevels.emplace(handle, Window{*this, {}, {}}).first->second;
    static const ext_foreign_toplevel_handle_v1_listener listener{
        .closed =
            [](void* data, ext_foreign_toplevel_handle_v1* handle) {
              auto& state = static_cast<Window*>(data)->state;
              ext_foreign_toplevel_handle_v1_destroy(handle);
              state.toplevels.erase(handle);
              emit state.owner.windowsChanged();
            },
        .done =
            [](void* data, ext_foreign_toplevel_handle_v1*) {
              auto& window = *static_cast<Window*>(data);
              window.published = window.pending;
              emit window.state.owner.windowsChanged();
            },
        .title = [](void* data, ext_foreign_toplevel_handle_v1*,
                    const char* title) { static_cast<Window*>(data)->pending.title = QString::fromUtf8(title); },
        .app_id = [](void* data, ext_foreign_toplevel_handle_v1*,
                     const char* id) { static_cast<Window*>(data)->pending.appId = QString::fromUtf8(id); },
        .identifier = [](void* data, ext_foreign_toplevel_handle_v1*,
                         const char* id) { static_cast<Window*>(data)->pending.id = QString::fromUtf8(id); }};
    ext_foreign_toplevel_handle_v1_add_listener(handle, &listener, &window);
  }

  void discoverHelpers() {
    auto* worker = new HelperDiscovery(display ? wl_display_get_fd(display) : -1, [this](HelperCapabilities result) {
      QMetaObject::invokeMethod(
          &owner,
          [this, result] {
            helpers = result;
            helperReady = true;
            publish();
          },
          Qt::QueuedConnection);
    });
    worker->moveToThread(&helperThread);
    QObject::connect(&helperThread, &QThread::started, worker, &HelperDiscovery::start, Qt::QueuedConnection);
    QObject::connect(&helperThread, &QThread::finished, worker, &QObject::deleteLater);
    helperThread.start();
  }

  void discover(bool desktopOnly = false) {
    if (started) {
      return;
    }
    started = true;
    desktopDiscovery = desktopOnly;
    display = qtDisplay();
    if (!display) {
      ownsDisplay = true;
      display = wl_display_connect(nullptr);
      if (!display) {
        helperReady = true;
        connectionFailed(QStringLiteral("Could not connect to Wayland."));
        return;
      }
      const int fd = wl_display_get_fd(display);
      read = new QSocketNotifier(fd, QSocketNotifier::Read, &owner);
      write = new QSocketNotifier(fd, QSocketNotifier::Write, &owner);
      write->setEnabled(false);
      QObject::connect(read, &QSocketNotifier::activated, &owner, [this] {
        if (wl_display_dispatch(display) < 0) {
          connectionFailed(QStringLiteral("Wayland connection was lost."));
        } else {
          flush();
        }
      });
      QObject::connect(write, &QSocketNotifier::activated, &owner, [this] { flush(); });
    }

    if (desktopOnly) {
      helperReady = true;
    } else {
      discoverHelpers();
    }
    registry = wl_display_get_registry(display);
    static const wl_registry_listener listener{
        .global =
            [](void* data, wl_registry*, uint32_t name, const char* interface, uint32_t version) {
              auto& self = *static_cast<State*>(data);
              if (QByteArrayView(interface) == "holonight_workspace_membership_v1" && version < 2) {
                return;
              }
              self.globals.insert(name, QByteArray(interface));
              if (!self.desktopDiscovery && !self.list &&
                  self.globals.value(name) == ext_foreign_toplevel_list_v1_interface.name) {
                self.bind(name);
              }
              if (!self.shm && self.globals.value(name) == wl_shm_interface.name) {
                self.shm = static_cast<wl_shm*>(wl_registry_bind(self.registry, name, &wl_shm_interface, 1));
              }
            },
        .global_remove = [](void* data, wl_registry*,
                            uint32_t name) { static_cast<State*>(data)->globals.remove(name); }};
    wl_registry_add_listener(registry, &listener, this);
    syncContext = new QObject(&owner);
    new DisplaySync(display, syncContext, [this](bool ok) {
      if (!ok) {
        connectionFailed(QStringLiteral("Wayland capability discovery timed out."));
        return;
      }
      // The registry listener binds the window list. Wait for its initial handles too.
      new DisplaySync(display, syncContext, [this](bool listed) {
        if (!listed) {
          connectionFailed(QStringLiteral("Wayland window discovery timed out."));
          return;
        }
        registryReady = true;
        publish();
      });
      flush();
    });
    flush();
  }

  CaptureSession& owner;
  CaptureCapabilities capabilities;
  QHash<uint32_t, QByteArray> globals;
  std::map<ext_foreign_toplevel_handle_v1*, Window> toplevels;
  wl_display* display = nullptr;
  wl_registry* registry = nullptr;
  ext_foreign_toplevel_list_v1* list = nullptr;
  wl_shm* shm = nullptr;
  QSocketNotifier* read = nullptr;
  QSocketNotifier* write = nullptr;
  QObject* syncContext = nullptr;
  QThread helperThread;
  HelperCapabilities helpers;
  QString connectionError;
  bool desktopDiscovery = false;
  bool ownsDisplay = false;
  bool started = false;
  bool registryReady = false;
  bool helperReady = false;
  bool published = false;
};

class WaylandAcquisition final : public DesktopAcquisition {
 public:
  WaylandAcquisition(const CaptureSession& session, CaptureTarget target, QString id = {}, bool decorations = false)
      : session_(&session), id_(std::move(id)), decorations_(decorations), target_(target) {
    timeout_.setSingleShot(true);
    timeout_.setTimerType(Qt::PreciseTimer);
    connect(&timeout_, &QTimer::timeout, this, [this] { fail(QStringLiteral("Window capture timed out.")); });
  }

  ~WaylandAcquisition() override { cancel(); }

  void start(CursorPolicy cursor) override {
    if (std::exchange(started_, true)) {
      return;
    }
    if (!session_) {
      fail(QStringLiteral("Window session ended."));
      return;
    }
    auto& state = *session_->state_;
    connect(state.syncContext, &QObject::destroyed, this, [this] { cancel(); });
    if (target_ != CaptureTarget::ActiveWindow) {
      capture(cursor);
      return;
    }
    if (state.capabilities.focus != FocusLookup::HoloNight || !state.has("holonight_workspace_membership_v1") ||
        !state.has("zwlr_foreign_toplevel_manager_v1")) {
      fail(QStringLiteral("Active window lookup is unavailable in this session."));
      return;
    }
    auto* manager = bind<zwlr_foreign_toplevel_manager_v1>(zwlr_foreign_toplevel_manager_v1_interface);
    auto* membership = bind<holonight_workspace_membership_v1>(holonight_workspace_membership_v1_interface, 2);
    if (!manager || !membership) {
      if (manager) zwlr_foreign_toplevel_manager_v1_destroy(manager);
      if (membership) holonight_workspace_membership_v1_destroy(membership);
      fail(QStringLiteral("Could not query window focus."));
      return;
    }
    focus_ = std::make_unique<FocusSnapshot>(manager, membership);
    syncFocus(cursor, false);
  }

 private:
  void syncFocus(CursorPolicy cursor, bool observed) {
    auto& state = *session_->state_;
    focusSync_ = new DisplaySync(state.display, this, [this, cursor, observed](bool ok) {
      focusSync_ = nullptr;
      if (!focus_) return;
      if (!ok) {
        fail(QStringLiteral("Window focus lookup timed out."));
      } else if (!observed) {
        syncFocus(cursor, true);
      } else {
        id_ = focus_->identifier();
        focus_.reset();
        if (id_.isEmpty()) {
          fail(QStringLiteral("There is no unique focused window with a capture ID."));
          return;
        }
        capture(cursor);
      }
    });
    state.flush();
  }

  void capture(CursorPolicy cursor) {
    if (target_ != CaptureTarget::Screen && !session_->containsWindow(id_)) {
      fail(QStringLiteral("The selected window closed before capture."));
      return;
    }
    auto& state = *session_->state_;
    auto* copy = bind<ext_image_copy_capture_manager_v1>(ext_image_copy_capture_manager_v1_interface);
    if (copy && state.shm && state.has(wl_shm_interface.name)) {
      const auto window =
          std::ranges::find_if(state.toplevels, [this](const auto& entry) { return entry.second.published.id == id_; });
      const bool pointer = cursor == CursorPolicy::Include;
      if (target_ == CaptureTarget::Screen) {
        if (auto* manager =
                bind<holonight_desktop_capture_manager_v1>(holonight_desktop_capture_manager_v1_interface)) {
          source_ = holonight_desktop_capture_manager_v1_create_source(manager, pointer);
          holonight_desktop_capture_manager_v1_destroy(manager);
        }
      } else if (decorations_ || state.capabilities.decorations) {
        if (auto* manager = bind<holonight_window_capture_manager_v1>(holonight_window_capture_manager_v1_interface)) {
          const uint32_t flags = (decorations_ ? HOLONIGHT_WINDOW_CAPTURE_MANAGER_V1_OPTIONS_DECORATIONS : 0) |
                                 (pointer ? HOLONIGHT_WINDOW_CAPTURE_MANAGER_V1_OPTIONS_CURSOR : 0);
          source_ = holonight_window_capture_manager_v1_create_source(manager, window->first, flags);
          holonight_window_capture_manager_v1_destroy(manager);
        }
      } else if (auto* manager = bind<ext_foreign_toplevel_image_capture_source_manager_v1>(
                     ext_foreign_toplevel_image_capture_source_manager_v1_interface)) {
        source_ = ext_foreign_toplevel_image_capture_source_manager_v1_create_source(manager, window->first);
        ext_foreign_toplevel_image_capture_source_manager_v1_destroy(manager);
      }
      if (source_) {
        capture_ = ext_image_copy_capture_manager_v1_create_session(
            copy, source_, pointer ? EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS : 0);
      }
    }
    if (copy) {
      ext_image_copy_capture_manager_v1_destroy(copy);
    }
    if (!capture_) {
      state.flush();
      fail(QStringLiteral("Could not start Wayland window capture."));
      return;
    }
    connect(session_, &CaptureSession::windowsChanged, this, [this] {
      if (capture_ && target_ != CaptureTarget::Screen && !session_->containsWindow(id_)) {
        fail(QStringLiteral("The selected window closed during capture."));
      }
    });
    static const ext_image_copy_capture_session_v1_listener listener{
        .buffer_size =
            [](void* data, ext_image_copy_capture_session_v1*, uint32_t width, uint32_t height) {
              auto& self = *static_cast<WaylandAcquisition*>(data);
              self.pending_.width = width;
              self.pending_.height = height;
            },
        .shm_format = [](void* data, ext_image_copy_capture_session_v1*,
                         uint32_t format) { static_cast<WaylandAcquisition*>(data)->pending_.formats.insert(format); },
        .dmabuf_device = [](void*, ext_image_copy_capture_session_v1*, wl_array*) {},
        .dmabuf_format = [](void*, ext_image_copy_capture_session_v1*, uint32_t, wl_array*) {},
        .done =
            [](void* data, ext_image_copy_capture_session_v1*) {
              auto& self = *static_cast<WaylandAcquisition*>(data);
              self.constraints_ = std::exchange(self.pending_, {});
              // The compositor can submit several batches in one dispatch, for example while resizing.
              QTimer::singleShot(0, &self, [&self] { self.requestFrame(); });
            },
        .stopped =
            [](void* data, ext_image_copy_capture_session_v1*) {
              static_cast<WaylandAcquisition*>(data)->fail(QStringLiteral("The compositor stopped window capture."));
            }};
    ext_image_copy_capture_session_v1_add_listener(capture_, &listener, this);
    timeout_.start(15000);
    state.flush();
  }

 public:
  void cancel() override {
    started_ = true;
    timeout_.stop();
    delete std::exchange(focusSync_, nullptr);
    focus_.reset();
    const bool hadResources = source_ || capture_;
    if (frame_) {
      ext_image_copy_capture_frame_v1_destroy(std::exchange(frame_, nullptr));
    }
    if (capture_) {
      ext_image_copy_capture_session_v1_destroy(std::exchange(capture_, nullptr));
    }
    if (source_) {
      ext_image_capture_source_v1_destroy(std::exchange(source_, nullptr));
    }
    if (buffer_) {
      wl_buffer_destroy(std::exchange(buffer_, nullptr));
    }
    if (pixels_ != MAP_FAILED) {
      munmap(std::exchange(pixels_, MAP_FAILED), size_t(size_));
    }
    if (hadResources) {
      session_->state_->flush();
    }
  }

 private:
  template <typename Proxy>
  Proxy* bind(const wl_interface& interface, uint32_t version = 1) {
    const auto& state = *session_->state_;
    const auto global = std::ranges::find(state.globals, QByteArray(interface.name));
    return global == state.globals.end()
               ? nullptr
               : static_cast<Proxy*>(wl_registry_bind(state.registry, global.key(), &interface, version));
  }

  void fail(const QString& reason) {
    cancel();
    emit failed(target_ == CaptureTarget::Screen ? QStringLiteral("Desktop capture failed.") : reason);
  }

  void requestFrame() {
    if (!capture_ || frame_) {
      return;
    }
    constexpr std::array supported{WL_SHM_FORMAT_XRGB8888, WL_SHM_FORMAT_ARGB8888, WL_SHM_FORMAT_XBGR8888,
                                   WL_SHM_FORMAT_ABGR8888, WL_SHM_FORMAT_RGB888,   WL_SHM_FORMAT_BGR888};
    const auto format =
        std::ranges::find_if(supported, [this](auto value) { return constraints_.formats.contains(value); });
    if (format == supported.end()) {
      fail(QStringLiteral("The compositor offers no supported shared-memory window format."));
      return;
    }
    format_ = *format;
    const bool packed = format_ == WL_SHM_FORMAT_RGB888 || format_ == WL_SHM_FORMAT_BGR888;
    // Keep packed rows aligned to both a whole pixel and a four-byte boundary.
    const auto stride = packed ? ((uint64_t(constraints_.width) * 3 + 11) / 12) * 12 : uint64_t(constraints_.width) * 4;
    constexpr auto limit = uint64_t(std::numeric_limits<int32_t>::max());
    if (!stride || !constraints_.height || stride > limit || constraints_.height > limit / stride) {
      fail(QStringLiteral("The compositor reported invalid window buffer dimensions."));
      return;
    }
    stride_ = int32_t(stride);
    size_ = int32_t(stride * constraints_.height);
    capturedSize_ = QSize(int(constraints_.width), int(constraints_.height));

    const int fd = memfd_create("holonight-window-capture", MFD_CLOEXEC);
    if (fd < 0) {
      fail(QStringLiteral("Could not allocate the window capture buffer."));
      return;
    }
    if (posix_fallocate(fd, 0, size_) == 0) {
      pixels_ = mmap(nullptr, size_t(size_), PROT_READ, MAP_SHARED, fd, 0);
    }
    if (pixels_ == MAP_FAILED) {
      close(fd);
      fail(QStringLiteral("Could not allocate the window capture buffer."));
      return;
    }
    auto* pool = wl_shm_create_pool(session_->state_->shm, fd, size_);
    close(fd);
    if (pool) {
      buffer_ = wl_shm_pool_create_buffer(pool, 0, capturedSize_.width(), capturedSize_.height(), stride_, format_);
      wl_shm_pool_destroy(pool);
    }
    if (buffer_) {
      frame_ = ext_image_copy_capture_session_v1_create_frame(capture_);
    }
    if (!frame_) {
      fail(QStringLiteral("Could not create a Wayland window capture frame."));
      return;
    }
    static const ext_image_copy_capture_frame_v1_listener listener{
        .transform = [](void* data, ext_image_copy_capture_frame_v1*,
                        uint32_t transform) { static_cast<WaylandAcquisition*>(data)->transform_ = transform; },
        .damage = [](void*, ext_image_copy_capture_frame_v1*, int32_t, int32_t, int32_t, int32_t) {},
        .presentation_time = [](void*, ext_image_copy_capture_frame_v1*, uint32_t, uint32_t, uint32_t) {},
        .ready = [](void* data, ext_image_copy_capture_frame_v1*) { static_cast<WaylandAcquisition*>(data)->ready(); },
        .failed =
            [](void* data, ext_image_copy_capture_frame_v1*, uint32_t) {
              static_cast<WaylandAcquisition*>(data)->fail(
                  QStringLiteral("The compositor rejected the window capture frame."));
            }};
    ext_image_copy_capture_frame_v1_add_listener(frame_, &listener, this);
    ext_image_copy_capture_frame_v1_attach_buffer(frame_, buffer_);
    ext_image_copy_capture_frame_v1_damage_buffer(frame_, 0, 0, capturedSize_.width(), capturedSize_.height());
    ext_image_copy_capture_frame_v1_capture(frame_);
    session_->state_->flush();
  }

  QImage readImage() const {
    const auto* bytes = static_cast<const uchar*>(pixels_);
    if (format_ == WL_SHM_FORMAT_RGB888 || format_ == WL_SHM_FORMAT_BGR888) {
      // wl_shm names the component order in the packed little-endian value.
      const auto format = format_ == WL_SHM_FORMAT_RGB888 ? QImage::Format_BGR888 : QImage::Format_RGB888;
      return QImage(bytes, capturedSize_.width(), capturedSize_.height(), stride_, format)
          .convertToFormat(QImage::Format_RGB32);
    }

    const bool alpha = format_ == WL_SHM_FORMAT_ARGB8888 || format_ == WL_SHM_FORMAT_ABGR8888;
    const bool swap = format_ == WL_SHM_FORMAT_XBGR8888 || format_ == WL_SHM_FORMAT_ABGR8888;
    QImage image(capturedSize_, alpha ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    if (image.isNull()) {
      return {};
    }
    for (int y = 0; y < image.height(); ++y) {
      const auto* row = bytes + qsizetype(y) * stride_;
      auto* target = reinterpret_cast<QRgb*>(image.scanLine(y));
      for (int x = 0; x < image.width(); ++x) {
        auto pixel = qFromLittleEndian<QRgb>(row + qsizetype(x) * 4);
        if (swap) {
          pixel = qRgba(qBlue(pixel), qGreen(pixel), qRed(pixel), qAlpha(pixel));
        }
        target[x] = alpha ? pixel : pixel | 0xff000000U;
      }
    }
    return image;
  }

  void ready() {
    auto image = readImage();
    if (transform_ > WL_OUTPUT_TRANSFORM_FLIPPED_270) {
      fail(QStringLiteral("The compositor reported an invalid window buffer transform."));
      return;
    }
    // Undo the compositor's counter-clockwise rotation, then its horizontal flip.
    if (const auto turns = transform_ % 4; turns != 0) {
      image = image.transformed(QTransform().rotate(90 * turns));
    }
    if (transform_ >= WL_OUTPUT_TRANSFORM_FLIPPED) {
      image.flip(Qt::Horizontal);
    }
    if (image.isNull()) {
      fail(QStringLiteral("Could not read the window capture buffer."));
      return;
    }
    cancel();
    // readImage already detached the pixels from the Wayland buffer.
    CaptureFrame result;
    result.image_ = std::move(image);
    emit captured(result);
  }

  QPointer<const CaptureSession> session_;
  QString id_;
  bool decorations_;
  CaptureTarget target_;
  std::unique_ptr<FocusSnapshot> focus_;
  DisplaySync* focusSync_ = nullptr;
  QTimer timeout_;
  struct Constraints {
    QSet<uint32_t> formats;
    uint32_t width = 0;
    uint32_t height = 0;
  };
  Constraints pending_;
  Constraints constraints_;
  ext_image_capture_source_v1* source_ = nullptr;
  ext_image_copy_capture_session_v1* capture_ = nullptr;
  ext_image_copy_capture_frame_v1* frame_ = nullptr;
  wl_buffer* buffer_ = nullptr;
  void* pixels_ = MAP_FAILED;
  QSize capturedSize_;
  uint32_t format_ = 0;
  uint32_t transform_ = WL_OUTPUT_TRANSFORM_NORMAL;
  int32_t stride_ = 0;
  int32_t size_ = 0;
  bool started_ = false;
};

std::unique_ptr<DesktopAcquisition> CaptureSession::windowAcquisition(QString id, bool decorations) {
  return std::make_unique<WaylandAcquisition>(*this, CaptureTarget::Window, std::move(id), decorations);
}

std::unique_ptr<DesktopAcquisition> CaptureSession::activeWindowAcquisition(bool decorations) {
  return std::make_unique<WaylandAcquisition>(*this, CaptureTarget::ActiveWindow, QString(), decorations);
}

void CaptureSession::discoverDesktop() { state_->discover(true); }

std::unique_ptr<DesktopAcquisition> CaptureSession::desktopAcquisition() const {
  return std::make_unique<WaylandAcquisition>(*this, CaptureTarget::Screen);
}

CaptureSession::CaptureSession(QObject* parent) : QObject(parent), state_(std::make_unique<State>(*this)) {}
CaptureSession::~CaptureSession() = default;

void CaptureSession::discover() {
  QTimer::singleShot(0, this, [this] { state_->discover(); });
}

const CaptureCapabilities& CaptureSession::capabilities() const { return state_->capabilities; }

QList<CaptureWindow> CaptureSession::windows() const {
  QList<CaptureWindow> windows;
  for (const auto& [handle, window] : state_->toplevels) {
    if (!window.published.id.isEmpty()) {
      windows.append(window.published);
    }
  }
  std::ranges::sort(windows, {}, &CaptureWindow::id);
  return windows;
}

bool CaptureSession::containsWindow(const QString& id) const {
  return !id.isEmpty() && std::ranges::count_if(state_->toplevels, [&](const auto& entry) {
                            return entry.second.published.id == id;
                          }) == 1;
}

void CaptureSession::afterHide(QObject* context, std::function<void(bool)> done) {
  if (auto* display = qtDisplay()) {
    new DisplaySync(display, context, std::move(done));
    wl_display_flush(display);
  } else {
    QTimer::singleShot(0, context, [done = std::move(done)] { done(true); });
  }
}

}  // namespace screenshot
