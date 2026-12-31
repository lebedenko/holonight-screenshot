#include "capture_controller.h"
#include "capture_session.h"
#include "ext-foreign-toplevel-list-server.h"
#include "ext-image-capture-source-server.h"
#include "ext-image-copy-capture-server.h"
#include "grim_acquisition.h"
#include "holonight-window-capture-server.h"
#include "holonight-workspace-membership-server.h"
#include "wlr-foreign-toplevel-management-unstable-server.h"
#include "workflow.h"

#include <QAccessible>
#include <QApplication>
#include <QColorSpace>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QDir>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPointer>
#include <QProcess>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScreen>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QSocketNotifier>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

using namespace screenshot;

namespace {
QString accessibleName(QQuickItem* item) {
  auto* interface = QAccessible::queryAccessibleInterface(item);
  return interface ? interface->text(QAccessible::Name) : QString();
}

// Software grabs can report DPR 1 even at fractional scale. Use the window scale
// and allow a little blending on the antialiased one-pixel HSV rings.
bool containsInk(const QImage& frame, QQuickItem* item, QRectF area, QColor ink, int tolerance = 8) {
  const auto dpr = item->window()->devicePixelRatio();
  const auto bounds =
      QRectF(item->mapToScene(area.topLeft()) * dpr, area.size() * dpr).toAlignedRect().intersected(frame.rect());
  for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
    for (int x = bounds.left(); x <= bounds.right(); ++x) {
      const auto pixel = frame.pixelColor(x, y);
      if (qAbs(pixel.red() - ink.red()) <= tolerance && qAbs(pixel.green() - ink.green()) <= tolerance &&
          qAbs(pixel.blue() - ink.blue()) <= tolerance) {
        return true;
      }
    }
  }
  return false;
}

void checkPixelInput(QQuickItem* input) {
  QVERIFY(input);
  QCOMPARE(input->property("text").toString(), QString("256"));
  const auto children = input->childItems();
  const auto unit = std::find_if(children.begin(), children.end(), [](QQuickItem* child) {
    return child->isVisible() && child->property("text").toString() == "px";
  });
  QVERIFY(unit != children.end());
  QVERIFY((*unit)->x() + (*unit)->width() <= input->width() + 0.5);
  QVERIFY(input->property("contentWidth").toReal() + input->property("leftPadding").toReal() <= (*unit)->x());
}

constexpr auto png = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC";

struct Registry {
  wl_display* display = wl_display_create();
  wl_event_loop* loop = wl_display_get_event_loop(display);
  QSocketNotifier events{wl_event_loop_get_fd(loop), QSocketNotifier::Read};
  QList<wl_resource*> handles;
  wl_resource* windowList = nullptr;
  QHash<wl_resource*, QString> windowIds;
  enum class Reply { Ready, Reject, Hold };
  Reply reply = Reply::Ready;
  QString capturedId;
  uint32_t format = WL_SHM_FORMAT_XRGB8888;
  uint32_t transform = WL_OUTPUT_TRANSFORM_NORMAL;
  uint32_t cursorOptions = 0;
  bool supersedeConstraints = false;
  int frameRequests = 0;
  int liveCaptureFrames = 0;
  int liveCaptureSessions = 0;

  Registry() {
    QObject::connect(&events, &QSocketNotifier::activated, &events, [this] {
      wl_event_loop_dispatch(loop, 0);
      wl_display_flush_clients(display);
    });
  }

  ~Registry() {
    events.setEnabled(false);
    wl_display_destroy_clients(display);
    wl_display_destroy(display);
  }

  int connectClient() {
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) < 0) {
      return -1;
    }
    if (!wl_client_create(display, fds[0])) {
      close(fds[0]);
      close(fds[1]);
      return -1;
    }
    return fds[1];
  }

  bool connectInProcess() {
    const int fd = connectClient();
    if (fd < 0) {
      return false;
    }
    qputenv("WAYLAND_SOCKET", QByteArray::number(fd));
    return true;
  }

  bool startCli(QProcess& cli, const QStringList& arguments,
                QProcessEnvironment environment = QProcessEnvironment::systemEnvironment()) {
    const int fd = connectClient();
    if (fd < 0) {
      return false;
    }
    constexpr int childFd = 198;
    environment.insert("WAYLAND_SOCKET", QString::number(childFd));
    cli.setProcessEnvironment(environment);
    cli.setChildProcessModifier([fd] {
      if (dup2(fd, childFd) < 0) {
        _exit(127);
      }
    });
    cli.start(QStringLiteral(SCREENSHOT_APP), arguments);
    close(fd);
    return true;
  }

  void advertise(const wl_interface& interface) {
    wl_global_create(display, &interface, 1, nullptr, [](wl_client*, void*, uint32_t, uint32_t) {});
  }

  void advertiseWindows(bool populate) {
    wl_global_create(
        display, &ext_foreign_toplevel_list_v1_interface, 1, populate ? this : nullptr,
        [](wl_client* client, void* data, uint32_t, uint32_t id) {
          auto* list = wl_resource_create(client, &ext_foreign_toplevel_list_v1_interface, 1, id);
          static const struct ext_foreign_toplevel_list_v1_interface listRequests{
              .stop = [](wl_client*, wl_resource* list) { ext_foreign_toplevel_list_v1_send_finished(list); },
              .destroy = [](wl_client*, wl_resource* list) { wl_resource_destroy(list); }};
          wl_resource_set_implementation(list, &listRequests, nullptr, nullptr);
          if (auto* self = static_cast<Registry*>(data)) {
            self->windowList = list;
            self->addWindow(client, list, "first");
            self->addWindow(client, list, "second");
          }
        });
  }

  void addWindow(wl_client* client, wl_resource* list, const char* id) {
    auto* handle = wl_resource_create(client, &ext_foreign_toplevel_handle_v1_interface, 1, 0);
    static const struct ext_foreign_toplevel_handle_v1_interface handleRequests{
        .destroy = [](wl_client*, wl_resource* handle) { wl_resource_destroy(handle); }};
    wl_resource_set_implementation(handle, &handleRequests, this, [](wl_resource* handle) {
      auto& self = *static_cast<Registry*>(wl_resource_get_user_data(handle));
      self.handles.removeOne(handle);
      self.windowIds.remove(handle);
    });
    handles.append(handle);
    windowIds.insert(handle, QString::fromLatin1(id));
    ext_foreign_toplevel_list_v1_send_toplevel(list, handle);
    ext_foreign_toplevel_handle_v1_send_identifier(handle, id);
    ext_foreign_toplevel_handle_v1_send_title(handle, "Duplicate title");
    ext_foreign_toplevel_handle_v1_send_app_id(handle, "test.app");
    ext_foreign_toplevel_handle_v1_send_done(handle);
  }

  uint32_t snapshotOptions = 0;
  int activeCount = 1;
  QByteArray focusId = "second";

  void advertiseDesktop() {
    wl_global_create(
        display, &holonight_window_capture_manager_v1_interface, 1, this,
        [](wl_client* client, void* data, uint32_t, uint32_t id) {
          auto* manager = wl_resource_create(client, &holonight_window_capture_manager_v1_interface, 1, id);
          static const struct holonight_window_capture_manager_v1_interface requests{
              .destroy = destroyResource,
              .create_source = [](wl_client* client, wl_resource* manager, uint32_t id, wl_resource* handle,
                                  uint32_t flags) {
                auto& self = *static_cast<Registry*>(wl_resource_get_user_data(manager));
                self.snapshotOptions = flags;
                self.capturedId = self.windowIds.value(handle);
                auto* source = wl_resource_create(client, &ext_image_capture_source_v1_interface, 1, id);
                static const struct ext_image_capture_source_v1_interface sourceRequests{.destroy = destroyResource};
                wl_resource_set_implementation(source, &sourceRequests, nullptr, nullptr);
              }};
          wl_resource_set_implementation(manager, &requests, data, nullptr);
        });
    wl_global_create(display, &zwlr_foreign_toplevel_manager_v1_interface, 1, this,
                     [](wl_client* client, void* data, uint32_t, uint32_t id) {
                       auto* manager = wl_resource_create(client, &zwlr_foreign_toplevel_manager_v1_interface, 1, id);
                       auto& self = *static_cast<Registry*>(data);
                       for (int i = 0; i < 2; ++i) {
                         auto* handle = wl_resource_create(client, &zwlr_foreign_toplevel_handle_v1_interface, 1, 0);
                         static const auto requests = [] {
                           struct zwlr_foreign_toplevel_handle_v1_interface impl{};
                           impl.destroy = destroyResource;
                           return impl;
                         }();
                         wl_resource_set_implementation(handle, &requests, i == 0 ? data : nullptr, nullptr);
                         zwlr_foreign_toplevel_manager_v1_send_toplevel(manager, handle);
                         wl_array states;
                         wl_array_init(&states);
                         if (i < self.activeCount) {
                           *static_cast<uint32_t*>(wl_array_add(&states, sizeof(uint32_t))) =
                               ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED;
                         }
                         zwlr_foreign_toplevel_handle_v1_send_state(handle, &states);
                         wl_array_release(&states);
                         zwlr_foreign_toplevel_handle_v1_send_done(handle);
                       }
                     });
    wl_global_create(
        display, &holonight_workspace_membership_v1_interface, 2, this,
        [](wl_client* client, void* data, uint32_t, uint32_t id) {
          auto* membership = wl_resource_create(client, &holonight_workspace_membership_v1_interface, 2, id);
          static const struct holonight_workspace_membership_v1_interface requests{
              .destroy = destroyResource,
              .observe =
                  [](wl_client* client, wl_resource*, uint32_t id, wl_resource* handle) {
                    auto* obs = wl_resource_create(client, &holonight_workspace_observation_v1_interface, 2, id);
                    static const struct holonight_workspace_observation_v1_interface impl{destroyResource, nullptr,
                                                                                          nullptr};
                    wl_resource_set_implementation(obs, &impl, nullptr, nullptr);
                    auto* registry = static_cast<Registry*>(wl_resource_get_user_data(handle));
                    holonight_workspace_observation_v1_send_assignment(obs, "desktop", 0);
                    holonight_workspace_observation_v1_send_capture_identifier(
                        obs, registry ? registry->focusId.constData() : "first");
                    holonight_workspace_observation_v1_send_done(obs);
                  },
              .subscribe_layout = nullptr};
          wl_resource_set_implementation(membership, &requests, data, nullptr);
        });
  }

  void advertiseDesktopSnapshot() {
    wl_global_create(
        display, &holonight_desktop_capture_manager_v1_interface, 1, this,
        [](wl_client* client, void* data, uint32_t, uint32_t id) {
          auto* manager = wl_resource_create(client, &holonight_desktop_capture_manager_v1_interface, 1, id);
          static const struct holonight_desktop_capture_manager_v1_interface requests{
              .destroy = destroyResource,
              .create_source = [](wl_client* client, wl_resource* manager, uint32_t id, uint32_t cursor) {
                auto& self = *static_cast<Registry*>(wl_resource_get_user_data(manager));
                self.snapshotOptions = cursor;
                auto* source = wl_resource_create(client, &ext_image_capture_source_v1_interface, 1, id);
                static const struct ext_image_capture_source_v1_interface sourceRequests{.destroy = destroyResource};
                wl_resource_set_implementation(source, &sourceRequests, nullptr, nullptr);
              }};
          wl_resource_set_implementation(manager, &requests, data, nullptr);
        });
  }

  void advertiseCapture(bool source = true, bool copy = true, bool shm = true) {
    if (shm) {
      QCOMPARE(wl_display_init_shm(display), 0);
      wl_display_add_shm_format(display, WL_SHM_FORMAT_RGB888);
      wl_display_add_shm_format(display, WL_SHM_FORMAT_BGR888);
    }
    if (source) {
      wl_global_create(
          display, &ext_foreign_toplevel_image_capture_source_manager_v1_interface, 1, this,
          [](wl_client* client, void* data, uint32_t, uint32_t id) {
            auto* manager =
                wl_resource_create(client, &ext_foreign_toplevel_image_capture_source_manager_v1_interface, 1, id);
            static const struct ext_foreign_toplevel_image_capture_source_manager_v1_interface requests{
                .create_source =
                    [](wl_client* client, wl_resource* manager, uint32_t id, wl_resource* handle) {
                      auto& self = *static_cast<Registry*>(wl_resource_get_user_data(manager));
                      self.capturedId = self.windowIds.value(handle);
                      auto* source = wl_resource_create(client, &ext_image_capture_source_v1_interface, 1, id);
                      static const struct ext_image_capture_source_v1_interface sourceRequests{.destroy =
                                                                                                   destroyResource};
                      wl_resource_set_implementation(source, &sourceRequests, nullptr, nullptr);
                    },
                .destroy = destroyResource};
            wl_resource_set_implementation(manager, &requests, data, nullptr);
          });
    }
    if (copy) {
      wl_global_create(display, &ext_image_copy_capture_manager_v1_interface, 1, this,
                       [](wl_client* client, void* data, uint32_t, uint32_t id) {
                         auto* manager =
                             wl_resource_create(client, &ext_image_copy_capture_manager_v1_interface, 1, id);
                         static const struct ext_image_copy_capture_manager_v1_interface requests{
                             .create_session = createCaptureSession,
                             .create_pointer_cursor_session = nullptr,
                             .destroy = destroyResource};
                         wl_resource_set_implementation(manager, &requests, data, nullptr);
                       });
    }
  }

  static void destroyResource(wl_client*, wl_resource* resource) { wl_resource_destroy(resource); }

  static void createCaptureSession(wl_client* client, wl_resource* manager, uint32_t id, wl_resource*,
                                   uint32_t options) {
    auto& self = *static_cast<Registry*>(wl_resource_get_user_data(manager));
    self.cursorOptions = options;
    auto* session = wl_resource_create(client, &ext_image_copy_capture_session_v1_interface, 1, id);
    static const struct ext_image_copy_capture_session_v1_interface requests{.create_frame = createCaptureFrame,
                                                                             .destroy = destroyResource};
    wl_resource_set_implementation(session, &requests, &self, [](wl_resource* session) {
      --static_cast<Registry*>(wl_resource_get_user_data(session))->liveCaptureSessions;
    });
    ++self.liveCaptureSessions;
    if (self.supersedeConstraints) {
      ext_image_copy_capture_session_v1_send_buffer_size(session, 2, 1);
      ext_image_copy_capture_session_v1_send_shm_format(session, WL_SHM_FORMAT_XRGB8888);
      ext_image_copy_capture_session_v1_send_done(session);
    }
    ext_image_copy_capture_session_v1_send_buffer_size(session, 3, 2);
    ext_image_copy_capture_session_v1_send_shm_format(session, self.format);
    ext_image_copy_capture_session_v1_send_done(session);
  }

  struct Frame {
    Registry& registry;
    wl_resource* buffer = nullptr;
    QRect damage;
  };

  static void createCaptureFrame(wl_client* client, wl_resource* session, uint32_t id) {
    auto& self = *static_cast<Registry*>(wl_resource_get_user_data(session));
    auto* frame = wl_resource_create(client, &ext_image_copy_capture_frame_v1_interface, 1, id);
    static const struct ext_image_copy_capture_frame_v1_interface requests{
        .destroy = destroyResource,
        .attach_buffer =
            [](wl_client*, wl_resource* frame, wl_resource* buffer) {
              static_cast<Frame*>(wl_resource_get_user_data(frame))->buffer = buffer;
            },
        .damage_buffer =
            [](wl_client*, wl_resource* frame, int32_t x, int32_t y, int32_t width, int32_t height) {
              static_cast<Frame*>(wl_resource_get_user_data(frame))->damage = QRect(x, y, width, height);
            },
        .capture = captureFrame};
    wl_resource_set_implementation(frame, &requests, new Frame{self}, [](wl_resource* frame) {
      auto* state = static_cast<Frame*>(wl_resource_get_user_data(frame));
      --state->registry.liveCaptureFrames;
      delete state;
    });
    ++self.liveCaptureFrames;
  }

  static void captureFrame(wl_client*, wl_resource* frame) {
    const auto& state = *static_cast<Frame*>(wl_resource_get_user_data(frame));
    auto& self = state.registry;
    ++self.frameRequests;
    if (self.reply == Reply::Hold) {
      return;
    }
    if (self.reply == Reply::Reject) {
      ext_image_copy_capture_frame_v1_send_failed(frame, EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
      return;
    }
    auto* buffer = wl_shm_buffer_get(state.buffer);
    QVERIFY(buffer);
    QCOMPARE(wl_shm_buffer_get_width(buffer), 3);
    QCOMPARE(wl_shm_buffer_get_height(buffer), 2);
    QCOMPARE(wl_shm_buffer_get_stride(buffer), 12);
    QCOMPARE(wl_shm_buffer_get_format(buffer), self.format);
    QCOMPARE(state.damage, QRect(0, 0, 3, 2));
    wl_shm_buffer_begin_access(buffer);
    auto* bytes = static_cast<uchar*>(wl_shm_buffer_get_data(buffer));
    const bool packed = self.format == WL_SHM_FORMAT_RGB888 || self.format == WL_SHM_FORMAT_BGR888;
    const bool redFirst = self.format == WL_SHM_FORMAT_BGR888;
    for (int y = 0; y < 2; ++y) {
      auto* pixel = bytes + y * 12;
      for (int x = 0; x < 3; ++x) {
        const auto red = uchar(20 + x * 30);
        const auto blue = uchar(80 + y * 40);
        *pixel++ = redFirst ? red : blue;
        *pixel++ = 40;
        *pixel++ = redFirst ? blue : red;
        if (!packed) {
          *pixel++ = 0;  // The unused X byte must not make the frame transparent.
        }
      }
    }
    wl_shm_buffer_end_access(buffer);
    ext_image_copy_capture_frame_v1_send_transform(frame, self.transform);
    ext_image_copy_capture_frame_v1_send_damage(frame, 0, 0, 3, 2);
    ext_image_copy_capture_frame_v1_send_presentation_time(frame, 0, 1, 0);
    ext_image_copy_capture_frame_v1_send_ready(frame);
  }

  void closeFirst() {
    ext_foreign_toplevel_handle_v1_send_closed(handles.front());
    wl_display_flush_clients(display);
  }
};

constexpr wl_interface screenProtocol{"zwlr_screencopy_manager_v1", 1, 0, nullptr, 0, nullptr};
constexpr wl_interface layerProtocol{"zwlr_layer_shell_v1", 1, 0, nullptr, 0, nullptr};
constexpr wl_interface layoutProtocol{"zwlr_output_manager_v1", 1, 0, nullptr, 0, nullptr};
bool writeHelper(const QDir& dir, const QString& name, const QByteArray& script) {
  QFile file(dir.filePath(name));
  return file.open(QIODevice::WriteOnly) && file.write("#!/bin/sh\n" + script) > 0 &&
         file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

QByteArray grimScript(bool toplevel) {
  QByteArray script = "if [ \"$1\" = -h ]; then\n";
  script += toplevel ? "  echo '  -T <identifier>  Capture a window.'\n" : "  echo '  -s <scale>'\n";
  script += "  exit 0\nfi\n";
  script += "if [ \"$3\" = -T ] && [ \"$4\" != second ]; then echo 'wrong capture ID' >&2; exit 1; fi\n";
  return script + "echo '" + png + "' | /usr/bin/base64 -d\n";
}

constexpr auto layout =
    R"(echo '[{"name":"test","enabled":true,"position":{"x":0,"y":0},"transform":"normal","scale":1,"modes":[{"width":1,"height":1,"refresh":60,"current":true}]}]')";

void sendWheel(QQuickWindow* window, QPoint pos, QPoint angle, QPoint pixel = {},
               Qt::KeyboardModifiers modifiers = Qt::ControlModifier, Qt::ScrollPhase phase = Qt::NoScrollPhase) {
  QWheelEvent event(pos, window->mapToGlobal(pos), pixel, angle, Qt::NoButton, modifiers, phase, false);
  QCoreApplication::sendEvent(window, &event);
}

class Notifications final : public QDBusVirtualObject {
 public:
  bool start() { return bus.registerVirtualObject(path, this) && bus.registerService(service); }

  ~Notifications() override {
    bus.unregisterService(service);
    bus.unregisterObject(path);
  }

  QString introspect(const QString&) const override { return {}; }

  bool handleMessage(const QDBusMessage& message, const QDBusConnection& connection) override {
    if (message.interface() != service || message.member() != "Notify") {
      return false;
    }
    calls.append(message);
    connection.send(message.createReply(QVariant::fromValue(1U)));
    return true;
  }

  void check(const QString& title, const QString& body = {}) const {
    QTRY_COMPARE(calls.size(), 1);
    const auto arguments = calls.first().arguments();
    QCOMPARE(arguments.size(), 8);
    QCOMPARE(arguments.at(3).toString(), title);
    QCOMPARE(arguments.at(4).toString(), body);
  }

  QList<QDBusMessage> calls;

 private:
  const QString service = QStringLiteral("org.freedesktop.Notifications");
  const QString path = QStringLiteral("/org/freedesktop/Notifications");
  QDBusConnection bus = QDBusConnection::sessionBus();
};

class SessionTest final : public QObject {
  Q_OBJECT
 private slots:
  void init() {
    QVERIFY(helpers.isValid());
    qputenv("PATH", helpers.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", helpers.filePath("config").toUtf8());
    qputenv("XDG_STATE_HOME", helpers.filePath("state").toUtf8());
    qputenv("XDG_CURRENT_DESKTOP", "labwc");
    qunsetenv("WAYLAND_SOCKET");
    qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
    qunsetenv("SWAYSOCK");
    QDir helperDir(helpers.path());
    for (const auto& name : {"config", "state"}) {
      QDir directory(helpers.filePath(name));
      if (directory.exists()) {
        QVERIFY(directory.removeRecursively());
      }
    }
    const auto files = helperDir.entryList(QDir::Files);
    for (const auto& path : files) {
      QVERIFY(helperDir.remove(path));
    }
  }

  void capabilities_data() {
    QTest::addColumn<QString>("missing");
    QTest::addColumn<QString>("desktop");
    QTest::addColumn<QStringList>("expected");
    QTest::newRow("labwc") << QString() << QString("labwc") << QStringList{"screen", "area", "window"};
    QTest::newRow("sway empty list") << QString() << QString("sway")
                                     << QStringList{"screen", "area", "window", "active-window"};
    QTest::newRow("hyprland") << QString() << QString("Hyprland")
                              << QStringList{"screen", "area", "window", "active-window"};
    QTest::newRow("no selection overlay") << QString("layer") << QString("labwc") << QStringList{"screen", "window"};
    QTest::newRow("no output capture") << QString("screen") << QString("labwc") << QStringList{"window"};
    QTest::newRow("no layout helper") << QString("layout") << QString("labwc") << QStringList{"window"};
    QTest::newRow("no list protocol") << QString("list") << QString("labwc") << QStringList{"screen", "area"};
    QTest::newRow("no image source") << QString("source") << QString("labwc") << QStringList{"screen", "area"};
    QTest::newRow("no image manager") << QString("image") << QString("labwc") << QStringList{"screen", "area"};
    QTest::newRow("no shm") << QString("shm") << QString("sway") << QStringList{"screen", "area", "active-window"};
    QTest::newRow("old grim") << QString("grim-T") << QString("sway") << QStringList{"screen", "area", "window"};
    QTest::newRow("no grim") << QString("grim") << QString("sway") << QStringList{"window"};
    QTest::newRow("no focus helper") << QString("focus") << QString("sway") << QStringList{"screen", "area", "window"};
  }

  void capabilities() {
    QFETCH(QString, missing);
    QFETCH(QString, desktop);
    QFETCH(QStringList, expected);
    qputenv("XDG_CURRENT_DESKTOP", desktop.toUtf8());
    Registry registry;
    if (missing != "layer") registry.advertise(layerProtocol);
    if (missing != "screen") registry.advertise(screenProtocol);
    registry.advertiseCapture(missing != "source", missing != "image", missing != "shm");
    if (missing != "list") registry.advertiseWindows(false);
    registry.advertise(layoutProtocol);

    if (missing != "grim") QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(missing != "grim-T")));
    if (missing != "layout") QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    if (missing != "focus") {
      QVERIFY(writeHelper(QDir(helpers.path()), "swaymsg", "echo '{}'"));
      QVERIFY(writeHelper(QDir(helpers.path()), "hyprctl", "echo '{}'"));
    }

    QVERIFY(registry.connectInProcess());
    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE(discovered.size(), 1);
    QVERIFY(session.windows().isEmpty());
    QStringList names;
    for (auto target : captureTargets) {
      if (session.capabilities().supports(target)) names.append(targetName(target));
    }
    QCOMPARE(names, expected);

    QProcess cli;
    QVERIFY(registry.startCli(cli, {"--list-targets"}));
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.exitCode(), 0);
    QJsonArray supported;
    for (const auto& name : expected) supported.append(name);
    QCOMPARE(cli.readAllStandardOutput().trimmed(), QJsonDocument(supported).toJson(QJsonDocument::Compact));
  }

  void helperCache() {
    QTemporaryDir runtime;
    QVERIFY(runtime.isValid());
    const auto counter = helpers.filePath("probes");
    const auto script =
        QByteArray("echo probe >> '") + QFile::encodeName(counter) + "'\n/usr/bin/sleep 0.15\necho '  -T <identifier>'";
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", script));

    const auto start = [&](QProcess& cli, const QString& socket, const QString& session) {
      auto environment = QProcessEnvironment::systemEnvironment();
      environment.insert("XDG_RUNTIME_DIR", runtime.path());
      environment.insert("WAYLAND_DISPLAY", socket);
      environment.insert("XDG_SESSION_ID", session);
      cli.setProcessEnvironment(environment);
      cli.start(QStringLiteral(SCREENSHOT_APP), {"--list-targets"});
    };
    const auto probes = [&] {
      QFile file(counter);
      return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
    };
    const auto socket = runtime.filePath("wayland-test");
    {
      Registry registry;
      QCOMPARE(wl_display_add_socket(registry.display, QFile::encodeName(socket).constData()), 0);
      registry.advertiseWindows(true);
      registry.advertiseCapture();

      QProcess first;
      QProcess second;
      start(first, socket, "first");
      start(second, socket, "first");
      QTRY_COMPARE(first.state(), QProcess::NotRunning);
      QTRY_COMPARE(second.state(), QProcess::NotRunning);
      QCOMPARE(first.readAllStandardOutput().trimmed(), QByteArray("[\"window\"]"));
      QCOMPARE(second.readAllStandardOutput().trimmed(), QByteArray("[\"window\"]"));
      QCOMPARE(probes(), 1);

      // Hold a warm launcher connection open and inspect its fresh subscription on the server.
      auto environment = first.processEnvironment();
      environment.insert("QT_QPA_PLATFORM", "offscreen");
      environment.insert("XDG_STATE_HOME", runtime.filePath("state"));
      QProcess launcher;
      launcher.setProcessEnvironment(environment);
      launcher.start(QStringLiteral(SCREENSHOT_APP));
      QTRY_COMPARE(registry.handles.size(), 2);
      const auto ini = runtime.filePath("state/holonight-screenshot/launcher.ini");
      QTRY_COMPARE(QSettings(ini, QSettings::IniFormat).value("target").toString(), QString("window"));
      QCOMPARE(probes(), 1);
      launcher.terminate();
      QTRY_COMPARE(launcher.state(), QProcess::NotRunning);

      start(first, socket, "second");
      QTRY_COMPARE(first.state(), QProcess::NotRunning);
      QCOMPARE(probes(), 2);
    }
    // Use a new listening socket while the server process and login session stay the same.
    Registry replacement;
    const auto replacementSocket = runtime.filePath("wayland-replacement");
    QCOMPARE(wl_display_add_socket(replacement.display, QFile::encodeName(replacementSocket).constData()), 0);
    QProcess fresh;
    start(fresh, replacementSocket, "second");
    QTRY_COMPARE(fresh.state(), QProcess::NotRunning);
    QCOMPARE(probes(), 3);
  }

  void launcherTargetFallback_data() {
    QTest::addColumn<QString>("stateHome");
    QTest::newRow("unset") << QString();
    QTest::newRow("empty") << QString::fromLatin1("");
    QTest::newRow("relative") << QStringLiteral("relative-state");
  }

  void launcherTargetFallback() {
    QFETCH(QString, stateHome);
    QTemporaryDir home;
    QVERIFY(home.isValid());
    Registry registry;
    registry.advertiseWindows(false);
    registry.advertiseCapture();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));

    const auto ini = home.filePath(".local/state/holonight-screenshot/launcher.ini");
    {
      QSettings settings(ini, QSettings::IniFormat);
      settings.setValue("target", "area");
      settings.setValue("delayMs", 10000);
      settings.setValue("includeCursor", true);
      settings.setValue("includeDecorations", true);
      settings.sync();
      QCOMPARE(settings.status(), QSettings::NoError);
    }

    QProcess launcher;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("HOME", home.path());
    if (stateHome.isNull()) {
      environment.remove("XDG_STATE_HOME");
    } else {
      environment.insert("XDG_STATE_HOME", stateHome);
    }
    QVERIFY(registry.startCli(launcher, {}, environment));
    QTRY_COMPARE(QSettings(ini, QSettings::IniFormat).value("target").toString(), QString("window"));
    launcher.terminate();
    QTRY_COMPARE(launcher.state(), QProcess::NotRunning);

    QProcess cli;
    QVERIFY(registry.startCli(cli, {"--list-targets"}, environment));
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.readAllStandardOutput().trimmed(), QByteArray("[\"window\"]"));
    QSettings settings(ini, QSettings::IniFormat);
    QCOMPARE(settings.value("target").toString(), QString("window"));
    QCOMPARE(settings.value("delayMs").toInt(), 10000);
    QVERIFY(settings.value("includeCursor").toBool());
    QVERIFY(settings.value("includeDecorations").toBool());
  }

  void slowProbe() {
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    const auto release = helpers.filePath("release");
    const auto script = QByteArray("while [ ! -e '") + QFile::encodeName(release) +
                        "' ]; do /usr/bin/sleep 0.02; done\necho '  -T <identifier>'";
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", script));
    QVERIFY(registry.connectInProcess());

    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    session.discover();
    QTRY_COMPARE(session.windows().size(), 2);
    QVERIFY(discovered.isEmpty());
    QFile gate(release);
    QVERIFY(gate.open(QIODevice::WriteOnly));
    gate.close();
    QTRY_COMPARE(discovered.size(), 1);
    QVERIFY(session.capabilities().supports(CaptureTarget::Window));
    session.discover();
    QTest::qWait(50);
    QCOMPARE(discovered.size(), 1);
  }

  void probeDeadline() {
    Registry registry;
    registry.advertiseWindows(false);
    registry.advertiseCapture();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", "exec /usr/bin/sleep 30"));
    QVERIFY(registry.connectInProcess());

    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE_WITH_TIMEOUT(discovered.size(), 1, 3500);
    QVERIFY(session.capabilities().supports(CaptureTarget::Window));
    QCOMPARE(session.capabilities().reason(CaptureTarget::ActiveWindow), QString("grim with -T support is required."));
  }

  void shutdownDuringProbe() {
    Registry registry;
    const auto pidPath = helpers.filePath("probe.pid");
    const auto script = QByteArray("echo $$ > '") + QFile::encodeName(pidPath) + "'\nexec /usr/bin/sleep 30";
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", script));
    QVERIFY(registry.connectInProcess());

    auto session = std::make_unique<CaptureSession>();
    QSignalSpy discovered(session.get(), &CaptureSession::discovered);
    session->discover();
    QTRY_VERIFY(QFileInfo(pidPath).size() > 0);
    QFile pidFile(pidPath);
    QVERIFY(pidFile.open(QIODevice::ReadOnly));
    const auto pid = pidFile.readAll().trimmed().toInt();
    QVERIFY(pid > 0);
    QCOMPARE(kill(pid, 0), 0);
    QElapsedTimer shutdown;
    shutdown.start();
    session.reset();
    QVERIFY(shutdown.elapsed() < 1000);
    QCOMPARE(kill(pid, 0), -1);
    QCOMPARE(errno, ESRCH);
    QCoreApplication::processEvents();
    QVERIFY(discovered.isEmpty());
  }

  void windowCapture_data() {
    QTest::addColumn<uint32_t>("format");
    QTest::addColumn<bool>("cursor");
    QTest::addColumn<uint32_t>("transform");
    QTest::addColumn<bool>("supersedeConstraints");
    QTest::newRow("odd-width BGR bytes") << uint32_t(WL_SHM_FORMAT_RGB888) << true
                                         << uint32_t(WL_OUTPUT_TRANSFORM_NORMAL) << false;
    QTest::newRow("odd-width RGB bytes with updated constraints")
        << uint32_t(WL_SHM_FORMAT_BGR888) << false << uint32_t(WL_OUTPUT_TRANSFORM_NORMAL) << true;
    QTest::newRow("XRGB32 rotated") << uint32_t(WL_SHM_FORMAT_XRGB8888) << false << uint32_t(WL_OUTPUT_TRANSFORM_90)
                                    << false;
  }

  void windowCapture() {
    QFETCH(uint32_t, format);
    QFETCH(bool, cursor);
    QFETCH(uint32_t, transform);
    QFETCH(bool, supersedeConstraints);
    Registry registry;
    registry.format = format;
    registry.transform = transform;
    registry.supersedeConstraints = supersedeConstraints;
    registry.advertiseWindows(true);
    registry.advertiseCapture();

    QVERIFY(registry.connectInProcess());
    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE(discovered.size(), 1);
    QVERIFY(session.capabilities().supports(CaptureTarget::Window));
    const auto rows = session.windows();
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.front().title, rows.back().title);
    QCOMPARE(rows.front().appId, QString("test.app"));
    QCOMPARE(rows.front().id, QString("first"));
    QCOMPARE(rows.back().id, QString("second"));

    auto acquisition = session.windowAcquisition(rows.back().id);
    std::optional<CaptureFrame> result;
    connect(acquisition.get(), &DesktopAcquisition::captured, this, [&](const CaptureFrame& frame) { result = frame; });
    acquisition->start(cursor ? CursorPolicy::Include : CursorPolicy::Exclude);
    QTRY_VERIFY(result.has_value());
    QCOMPARE(registry.capturedId, QString("second"));
    QCOMPARE(registry.cursorOptions, cursor ? uint32_t(EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS) : 0U);
    QCOMPARE(registry.frameRequests, 1);
    const bool rotated = transform == WL_OUTPUT_TRANSFORM_90;
    QCOMPARE(result->image().size(), rotated ? QSize(2, 3) : QSize(3, 2));
    for (int y = 0; y < 2; ++y) {
      for (int x = 0; x < 3; ++x) {
        const QPoint point = rotated ? QPoint(1 - y, x) : QPoint(x, y);
        QCOMPARE(result->image().pixelColor(point), QColor(20 + x * 30, 40, 80 + y * 40));
      }
    }
    QVERIFY(!result->desktopMapping());
    QTRY_COMPARE(registry.liveCaptureFrames, 0);
    QCOMPARE(registry.liveCaptureSessions, 0);
  }

  void windowCaptureInterrupted_data() {
    QTest::addColumn<QString>("action");
    QTest::addColumn<QString>("error");
    QTest::newRow("closed during delay") << QString("delay") << QString("The selected window closed before capture.");
    QTest::newRow("closed during copy") << QString("close") << QString("The selected window closed during capture.");
    QTest::newRow("rejected") << QString("reject") << QString("The compositor rejected the window capture frame.");
    QTest::newRow("canceled") << QString("cancel") << QString();
    QTest::newRow("timeout") << QString("timeout") << QString("Window capture timed out.");
  }

  void windowCaptureInterrupted() {
    QFETCH(QString, action);
    QFETCH(QString, error);
    Registry registry;
    registry.reply = action == "reject" ? Registry::Reply::Reject : Registry::Reply::Hold;
    registry.advertiseWindows(true);
    registry.advertiseCapture();

    QVERIFY(registry.connectInProcess());
    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE(discovered.size(), 1);

    auto acquisition = session.windowAcquisition("first");
    using namespace std::chrono_literals;
    CaptureController controller(*acquisition, action == "delay" ? 250ms : 0ms, CursorPolicy::Exclude);
    QSignalSpy failed(&controller, &CaptureController::failed);
    QSignalSpy captured(acquisition.get(), &DesktopAcquisition::captured);
    QSignalSpy canceled(&controller, &CaptureController::canceled);
    QElapsedTimer elapsed;
    elapsed.start();
    if (action != "delay") {
      QTRY_COMPARE(registry.frameRequests, 1);
    }
    if (action == "delay" || action == "close") {
      registry.closeFirst();
    } else if (action == "cancel") {
      controller.cancel();
      QCOMPARE(canceled.size(), 1);
    }
    if (error.isEmpty()) {
      QTRY_COMPARE(registry.liveCaptureFrames, 0);
      QVERIFY(failed.isEmpty());
    } else {
      QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, action == "timeout" ? 16500 : 5000);
      QCOMPARE(failed.front().front().toString(), error);
    }
    if (action == "timeout") {
      QVERIFY(elapsed.elapsed() >= 15000);
    }
    QTRY_COMPARE(registry.liveCaptureFrames, 0);
    QCOMPARE(registry.liveCaptureSessions, 0);
    QVERIFY(captured.isEmpty());
  }

  void desktopSnapshot() {
    Registry registry;
    registry.advertiseDesktopSnapshot();
    registry.advertiseCapture(false);
    registry.advertise(layoutProtocol);
    registry.advertise(layerProtocol);
    QByteArray geometry(layout);
    geometry.replace("\"width\":1,\"height\":1", "\"width\":3,\"height\":2");
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", geometry));
    QVERIFY(registry.connectInProcess());
    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE(discovered.size(), 1);
    QVERIFY(session.capabilities().desktopSnapshot);
    for (auto target : {CaptureTarget::Screen, CaptureTarget::Area}) {
      QVERIFY(session.capabilities().supports(target));
      GrimAcquisition acquisition(session, target);
      std::optional<CaptureFrame> result;
      connect(&acquisition, &GrimAcquisition::captured, this, [&](const CaptureFrame& frame) { result = frame; });
      const bool cursor = target == CaptureTarget::Screen;
      acquisition.start(cursor ? CursorPolicy::Include : CursorPolicy::Exclude);
      QTRY_VERIFY(result.has_value());
      QCOMPARE(registry.snapshotOptions, uint32_t(cursor));
      QCOMPARE(registry.cursorOptions, uint32_t(cursor));
      QCOMPARE(result->image().size(), QSize(3, 2));
      QCOMPARE(result->image().pixelColor(2, 1), QColor(80, 40, 120));
      QVERIFY(result->desktopMapping());
      QCOMPARE(result->desktopMapping()->outputs.size(), 1);
    }
    registry.reply = Registry::Reply::Reject;
    GrimAcquisition failed(session, CaptureTarget::Screen);
    QSignalSpy failure(&failed, &GrimAcquisition::failed);
    failed.start(CursorPolicy::Exclude);
    QTRY_COMPARE(failure.size(), 1);
    QCOMPARE(failure.first().first().toString(), QString("Desktop capture failed."));
    QCOMPARE(registry.frameRequests, 3);
  }

  void screenWithoutCountdown() {
    Registry registry;
    registry.advertiseDesktopSnapshot();
    registry.advertiseCapture(false);
    registry.advertise(layoutProtocol);
    QByteArray geometry(layout);
    geometry.replace("\"width\":1,\"height\":1", "\"width\":3,\"height\":2");
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", geometry));
    const auto destination = helpers.filePath("delayed.png");
    QProcess cli;
    QElapsedTimer elapsed;
    elapsed.start();
    QVERIFY(
        registry.startCli(cli, {"--no-countdown", "--delay-ms", "500", "--include-cursor", "--output", destination}));
    QTRY_COMPARE(registry.frameRequests, 1);
    QVERIFY(elapsed.elapsed() >= 500);
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.exitCode(), 0);
    QCOMPARE(registry.frameRequests, 1);
    QCOMPARE(registry.snapshotOptions, 1U);
    const QImage saved(destination);
    QCOMPARE(saved.size(), QSize(3, 2));
    QCOMPARE(saved.pixelColor(2, 1), QColor(80, 40, 120));
  }

  void activeWindowWithoutCountdown() {
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    registry.advertiseDesktop();
    registry.focusId = "first";
    QProcess cli;
    QVERIFY(registry.startCli(cli, {"--target", "active-window", "--delay-ms", "500", "--no-countdown", "--output",
                                    helpers.filePath("active.png")}));
    QTRY_VERIFY(registry.windowList);
    QTest::qWait(100);
    QCOMPARE(registry.frameRequests, 0);
    registry.focusId = "second";
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.exitCode(), 0);
    QCOMPARE(registry.capturedId, "second");
    QCOMPARE(registry.frameRequests, 1);
  }

  void desktopFocusAtExpiry() {
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    registry.advertiseDesktop();
    QVERIFY(registry.connectInProcess());
    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE(discovered.size(), 1);
    QCOMPARE(session.capabilities().focus, FocusLookup::HoloNight);
    QVERIFY(session.capabilities().supports(CaptureTarget::ActiveWindow));
    QVERIFY(session.capabilities().decorations);
    registry.focusId = "first";
    auto acquisition = session.activeWindowAcquisition(true);
    CaptureController controller(*acquisition, std::chrono::milliseconds(25), CursorPolicy::Include);
    QSignalSpy result(&controller, &CaptureController::captured);
    registry.focusId = "second";
    QTRY_COMPARE(result.size(), 1);
    QCOMPARE(registry.capturedId, "second");
    QCOMPARE(registry.snapshotOptions, 3U);
    QCOMPARE(registry.cursorOptions, 1U);
    for (int count : {0, 2, 1}) {
      registry.activeCount = count;
      registry.focusId = "closed";
      auto invalid = session.activeWindowAcquisition();
      QSignalSpy failed(invalid.get(), &DesktopAcquisition::failed);
      invalid->start(CursorPolicy::Exclude);
      QTRY_COMPARE(failed.size(), 1);
      QCOMPARE(registry.frameRequests, 1);
    }
  }

  void focusAtExpiry_data() {
    QTest::addColumn<QString>("desktop");
    QTest::newRow("hyprland") << QString("Hyprland");
    QTest::newRow("sway") << QString("sway");
  }

  void focusAtExpiry() {
    QFETCH(QString, desktop);
    qputenv("XDG_CURRENT_DESKTOP", desktop.toUtf8());
    Registry registry;
    registry.advertiseWindows(false);
    registry.advertiseCapture();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    const auto helper = desktop == "Hyprland" ? QString("hyprctl") : QString("swaymsg");
    QVERIFY(writeHelper(QDir(helpers.path()), helper, "echo '{}'"));
    QVERIFY(registry.connectInProcess());
    CaptureSession session;
    QSignalSpy discovered(&session, &CaptureSession::discovered);
    session.discover();
    QTRY_COMPARE(discovered.size(), 1);
    QVERIFY(session.capabilities().supports(CaptureTarget::ActiveWindow));

    GrimAcquisition empty(session, CaptureTarget::ActiveWindow);
    QSignalSpy failed(&empty, &DesktopAcquisition::failed);
    empty.start(CursorPolicy::Exclude);
    QTRY_COMPARE(failed.size(), 1);
    QVERIFY(failed.front().front().toString().contains("no focused window"));
    QVERIFY(session.capabilities().supports(CaptureTarget::ActiveWindow));

    using namespace std::chrono_literals;
    GrimAcquisition focused(session, CaptureTarget::ActiveWindow);
    CaptureController delayed(focused, 50ms, CursorPolicy::Exclude);
    bool captured = false;
    connect(&delayed, &CaptureController::captured, this, [&] { captured = true; });
    QVERIFY(writeHelper(
        QDir(helpers.path()), helper,
        desktop == "Hyprland"
            ? R"(echo '{"stableId":"second"}')"
            : R"(echo '{"nodes":[{"floating_nodes":[{"focused":true,"foreign_toplevel_identifier":"second"}]}]}')"));
    QTRY_VERIFY(captured);
  }

  void launcherRestoresEditorAndPresetDelay() {
    Registry registry;
    registry.advertiseDesktop();
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    const auto originalState = qgetenv("XDG_STATE_HOME");
    const auto restoreState = qScopeGuard([originalState] {
      if (originalState.isNull()) {
        qunsetenv("XDG_STATE_HOME");
      } else {
        qputenv("XDG_STATE_HOME", originalState);
      }
    });
    QTemporaryDir state;
    QVERIFY(state.isValid());
    QVERIFY(qputenv("XDG_STATE_HOME", state.path().toUtf8()));
    const auto ini = state.filePath("holonight-screenshot/launcher.ini");
    QSettings settings(ini, QSettings::IniFormat);
    settings.setValue("delayMs", 1234);
    settings.sync();

    {
      QVERIFY(registry.connectInProcess());
      Workflow launcher({});
      launcher.start();
      QTRY_COMPARE(launcher.target(), QString("window"));
      QCOMPARE(launcher.delayMs(), 0);
      QVERIFY(!launcher.openEditor());
      launcher.setDelayMs(5000);
      launcher.setDelayMs(1234);
      QCOMPARE(launcher.delayMs(), 5000);
      QVERIFY(!launcher.includeDecorations());
      launcher.setIncludeDecorations(true);
      QVERIFY(!launcher.includeCursor());
      launcher.setOpenEditor(true);
    }

    QVERIFY(registry.connectInProcess());
    Workflow launcher({});
    launcher.start();
    QCOMPARE(launcher.delayMs(), 5000);
    QVERIFY(launcher.openEditor());
    QVERIFY(launcher.includeDecorations());
    QTRY_COMPARE(launcher.target(), QString("window"));
    launcher.startCapture();
    QCOMPARE(launcher.page(), QString("picker"));
  }

  void pickerIconsFollowAppId() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const auto oldDataHome = qgetenv("XDG_DATA_HOME");
    const auto oldSearchPaths = QIcon::themeSearchPaths();
    const auto oldTheme = QIcon::themeName();
    const auto restore = qScopeGuard([&] {
      if (oldDataHome.isNull()) {
        qunsetenv("XDG_DATA_HOME");
      } else {
        qputenv("XDG_DATA_HOME", oldDataHome);
      }
      QIcon::setThemeSearchPaths(oldSearchPaths);
      QIcon::setThemeName(oldTheme);
    });
    qputenv("XDG_DATA_HOME", data.path().toUtf8());

    const QDir dir(data.path());
    const auto write = [&dir](const QString& path, const QByteArray& contents) {
      QFile file(dir.filePath(path));
      return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    };
    QVERIFY(dir.mkpath("applications"));
    QVERIFY(dir.mkpath("icons/picker-test/24x24"));
    QVERIFY(write("icons/picker-test/index.theme",
                  "[Icon Theme]\nName=Picker Test\nDirectories=24x24\n[24x24]\nSize=24\nType=Fixed\n"));
    QIcon::setThemeSearchPaths({dir.filePath("icons")});
    QIcon::setThemeName("picker-test");

    QImage pixels(24, 24, QImage::Format_ARGB32);
    pixels.fill(Qt::red);
    QVERIFY(pixels.save(dir.filePath("icons/picker-test/24x24/picker-test-red.png")));
    const auto absoluteIcon = dir.filePath("blue # %2F ü.png");
    pixels.fill(Qt::blue);
    QVERIFY(pixels.save(absoluteIcon));
    QVERIFY(write("applications/test.app.desktop", "[Desktop Entry]\nName=Duplicate title\nIcon=picker-test-red\n"));
    QVERIFY(write("applications/absolute.desktop", "[Desktop Entry]\nName=Absolute\nIcon=" + absoluteIcon.toUtf8()));
    QVERIFY(write("applications/unresolved.desktop", "[Desktop Entry]\nName=Unresolved\nIcon=picker-test-absent\n"));

    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Window});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("picker"));
    QTRY_VERIFY(QGuiApplication::focusWindow() && QGuiApplication::focusWindow()->objectName() == "window-picker");
    auto* window = QGuiApplication::focusWindow();
    auto* list = window->findChild<QQuickItem*>("window-picker-list");
    QVERIFY(list);
    QTRY_COMPARE(list->property("count").toInt(), 2);
    auto* content = list->property("contentItem").value<QQuickItem*>();
    QVERIFY(content);
    QQuickItem* row = nullptr;
    const auto findFirstRow = [&] {
      const auto children = content->childItems();
      for (auto* item : children) {
        if (item->property("windowId").toString() == "first") {
          row = item;
          return true;
        }
      }
      return false;
    };
    QTRY_VERIFY(findFirstRow());
    const QPointer<QQuickItem> originalRow = row;
    const QPointer<QQuickItem> icon = row->findChild<QQuickItem*>("window-picker-app-icon");
    QVERIFY(icon);
    const auto iconPixel = [icon] {
      if (!icon) {
        return QColor();
      }
      const auto url = icon->property("source").toUrl();
      auto* provider = static_cast<QQuickImageProvider*>(qmlEngine(icon)->imageProvider(url.host()));
      if (!provider) {
        return QColor();
      }
      const auto pixmap = provider->requestPixmap(url.toString(QUrl::RemoveScheme | QUrl::RemoveAuthority).mid(1),
                                                  nullptr, QSize(24, 24));
      return pixmap.isNull() ? QColor() : pixmap.toImage().pixelColor(0, 0);
    };
    QCOMPARE(iconPixel(), QColor(Qt::red));
    QCOMPARE(row->property("subtitle").toString(), QString());
    workflow.selectWindow("first");

    const auto updateAppId = [&registry](const char* appId) {
      auto* handle = registry.handles.front();
      ext_foreign_toplevel_handle_v1_send_app_id(handle, appId);
      ext_foreign_toplevel_handle_v1_send_done(handle);
      wl_display_flush_clients(registry.display);
    };
    workflow.setWindowSearch(" DuPLiCaTe ");
    updateAppId("absolute");
    QTRY_VERIFY(originalRow && originalRow->property("appIcon").toString() == absoluteIcon);
    QCOMPARE(iconPixel(), QColor(Qt::blue));
    updateAppId("unresolved");
    QTRY_VERIFY(originalRow && originalRow->property("appIcon").toString() == "picker-test-absent");
    QCOMPARE(iconPixel(), QColor(Qt::transparent));
    QVERIFY(originalRow);
    QVERIFY(findFirstRow());
    QCOMPARE(row, originalRow.data());
    QCOMPARE(workflow.selectedWindow(), QString("first"));

    workflow.setWindowSearch(" bSoLu ");
    QCOMPARE(workflow.windows()->rowCount(), 0);
    QVERIFY(workflow.selectedWindow().isEmpty());
    updateAppId("absolute");
    QTRY_COMPARE(workflow.windows()->rowCount(), 1);
    QVERIFY(workflow.selectedWindow().isEmpty());
    workflow.selectWindow("first");
    QCOMPARE(workflow.selectedWindow(), QString("first"));
    updateAppId("unresolved");
    QTRY_COMPARE(workflow.windows()->rowCount(), 0);
    QVERIFY(workflow.selectedWindow().isEmpty());
  }

  void pickerTypingCapture_data() {
    QTest::addColumn<bool>("cli");
    QTest::addColumn<bool>("navigate");
    QTest::addColumn<int>("delay");
    QTest::newRow("launcher first") << false << false << 0;
    QTest::newRow("launcher next") << false << true << 0;
    QTest::newRow("cli first") << true << false << 0;
    QTest::newRow("cli next") << true << true << 0;
    QTest::newRow("cli without countdown") << true << true << 500;
  }

  void pickerTypingCapture() {
    QFETCH(bool, cli);
    QFETCH(bool, navigate);
    QFETCH(int, delay);
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    QVERIFY(registry.connectInProcess());
    Workflow workflow(
        cli ? Options{.delayMs = delay, .noCountdown = delay > 0, .target = CaptureTarget::Window, .editor = true}
            : Options{});
    workflow.start();
    if (!cli) {
      QTRY_COMPARE(workflow.target(), QString("window"));
      workflow.setOpenEditor(true);
      workflow.startCapture();
    }
    QTRY_COMPARE(workflow.page(), QString("picker"));
    QTRY_VERIFY(QGuiApplication::focusWindow() && QGuiApplication::focusWindow()->objectName() == "window-picker");
    auto* window = QGuiApplication::focusWindow();
    auto* search = window->findChild<QQuickItem*>("window-picker-search");
    QVERIFY(search && search->hasActiveFocus());
    QVERIFY(workflow.selectedWindow().isEmpty());
    QTest::keyClick(window, Qt::Key_D);
    QCOMPARE(workflow.selectedWindow(), QString("first"));
    QTest::keyClick(window, Qt::Key_U);
    QCOMPARE(workflow.windowSearch(), QString("du"));
    QVERIFY(search->hasActiveFocus());
    if (navigate) {
      QTest::keyClick(window, Qt::Key_Down);
      QCOMPARE(workflow.selectedWindow(), QString("second"));
    }
    QElapsedTimer elapsed;
    elapsed.start();
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(registry.frameRequests, 1);
    QVERIFY(elapsed.elapsed() >= delay);
    QTRY_COMPARE(workflow.page(), QString("editor"));
    QCOMPARE(registry.capturedId, navigate ? QString("second") : QString("first"));
  }

  void pickerSearch() {
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    QVERIFY(registry.connectInProcess());
    Workflow workflow({});
    workflow.start();
    QTRY_COMPARE(workflow.target(), QString("window"));
    workflow.startCapture();
    QTRY_COMPARE(workflow.page(), QString("picker"));
    QTRY_VERIFY(QGuiApplication::focusWindow() && QGuiApplication::focusWindow()->objectName() == "window-picker");
    auto* window = QGuiApplication::focusWindow();
    auto* search = window->findChild<QQuickItem*>("window-picker-search");
    auto* list = window->findChild<QQuickItem*>("window-picker-list");
    auto* empty = window->findChild<QQuickItem*>("window-picker-empty");
    auto* capture = window->findChild<QQuickItem*>("window-picker-capture");
    auto* cancel = window->findChild<QQuickItem*>("window-picker-cancel");
    QVERIFY(search && list && empty && capture && cancel);
    auto* model = workflow.windows();
    QTRY_COMPARE(workflow.unfilteredWindowCount(), 2);
    workflow.setWindowSearch("  pLiCaTE  ");
    QCOMPARE(model->rowCount(), 2);
    QCOMPARE(model->index(0, 0).data(WindowPickerModel::WindowId).toString(), QString("first"));
    QCOMPARE(model->index(1, 0).data(WindowPickerModel::WindowId).toString(), QString("second"));
    QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
    QVERIFY(search->hasActiveFocus());
    QCOMPARE(search->property("selectedText").toString(), workflow.windowSearch());
    QTest::keyClick(window, Qt::Key_J);
    QTest::keyClick(window, Qt::Key_K);
    QCOMPARE(workflow.windowSearch(), QString("jk"));
    QCOMPARE(model->rowCount(), 0);
    QTRY_VERIFY(empty->isVisible());
    QCOMPARE(empty->property("text").toString(), QString("No matching windows"));
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(workflow.windowSearch().isEmpty());
    QCOMPARE(model->rowCount(), 2);
    QVERIFY(workflow.selectedWindow().isEmpty());
    QTest::keyClick(window, Qt::Key_Tab);
    QVERIFY(list->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab);
    QVERIFY(cancel->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Backtab, Qt::ShiftModifier);
    QVERIFY(list->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Backtab, Qt::ShiftModifier);
    QVERIFY(search->hasActiveFocus());

    workflow.setWindowSearch("ÉDI");
    const auto rename = [&](const char* title) {
      auto* handle = registry.handles.at(1);
      ext_foreign_toplevel_handle_v1_send_title(handle, title);
      ext_foreign_toplevel_handle_v1_send_done(handle);
      wl_display_flush_clients(registry.display);
    };
    rename("My éditeur");
    QTRY_COMPARE(model->rowCount(), 1);
    QVERIFY(!capture->isEnabled());
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(workflow.page(), QString("picker"));
    QTest::keyClick(window, Qt::Key_Down);
    QVERIFY(list->hasActiveFocus());
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    QTest::keyClick(window, Qt::Key_K);
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    workflow.setWindowSearch("   ");
    QCOMPARE(model->rowCount(), 2);
    QVERIFY(workflow.selectedWindow().isEmpty());
    workflow.setWindowSearch("éditeur");
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    workflow.setWindowSearch("missing");
    QVERIFY(workflow.selectedWindow().isEmpty());
    QVERIFY(!capture->isEnabled());
    workflow.selectWindow("second");
    workflow.confirmWindow();
    QCOMPARE(workflow.page(), QString("picker"));
    workflow.setWindowSearch("Duplicate");
    QCOMPARE(workflow.selectedWindow(), QString("first"));
    QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(workflow.selectedWindow(), QString("first"));
    rename("Duplicate title");
    QTRY_COMPARE(model->rowCount(), 2);
    QTest::keyClick(window, Qt::Key_J);
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    rename("Other");
    QTRY_VERIFY(workflow.selectedWindow().isEmpty());
    QVERIFY(!capture->isEnabled());
    workflow.cancelPicker();
    workflow.startCapture();
    QTRY_VERIFY(window->isActive());
    QVERIFY(workflow.windowSearch().isEmpty());
    QVERIFY(search->property("text").toString().isEmpty());
    QVERIFY(search->hasActiveFocus());
    registry.closeFirst();
    QTRY_COMPARE(workflow.unfilteredWindowCount(), 1);
    ext_foreign_toplevel_handle_v1_send_closed(registry.handles.back());
    wl_display_flush_clients(registry.display);
    QTRY_COMPARE(workflow.unfilteredWindowCount(), 0);
    QTRY_VERIFY(empty->isVisible());
    QCOMPARE(empty->property("text").toString(), QString("No open windows"));
    QTest::keyClick(window, Qt::Key_Escape);
    QCOMPARE(workflow.page(), QString("launcher"));
  }

  void pickerSelectionSurvivesTitleChanges_data() {
    QTest::addColumn<bool>("cli");
    QTest::newRow("launcher") << false;
    QTest::newRow("cli") << true;
  }

  void pickerSelectionSurvivesTitleChanges() {
    QFETCH(bool, cli);
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow(cli ? Options{.target = CaptureTarget::Window} : Options{});
    workflow.start();
    if (!cli) {
      QTRY_COMPARE(workflow.target(), QString("window"));
      workflow.startCapture();
    }
    QTRY_COMPARE(workflow.page(), QString("picker"));
    QTRY_VERIFY(QGuiApplication::focusWindow() && QGuiApplication::focusWindow()->objectName() == "window-picker");
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    QVERIFY(window);
    auto* list = window->findChild<QQuickItem*>("window-picker-list");
    auto* capture = window->findChild<QQuickItem*>("window-picker-capture");
    QVERIFY(list && capture);
    QCOMPARE(workflow.selectedWindow(), QString());
    QVERIFY(!capture->isEnabled());
    QTest::keyClick(window, Qt::Key_Return);
    QTest::keyClick(window, Qt::Key_Enter);
    QCOMPARE(workflow.page(), QString("picker"));

    QTRY_COMPARE(list->property("count").toInt(), 2);
    auto* content = list->property("contentItem").value<QQuickItem*>();
    QVERIFY(content);
    const auto secondRow = [content]() -> QQuickItem* {
      const auto children = content->childItems();
      for (auto* item : children) {
        if (item->y() > 0 && item->property("hovered").isValid()) {
          return item;
        }
      }
      return nullptr;
    };
    QTRY_VERIFY(secondRow());
    auto* item = secondRow();
    QVERIFY(item);
    const auto point = item->mapToScene(item->boundingRect().center()).toPoint();
    const QPointer<QQuickItem> row = item;
    const auto enterAt = [window](const QPoint& position) {
      QEnterEvent enter(position, position, window->mapToGlobal(position));
      QCoreApplication::sendEvent(window, &enter);
    };
    const auto moveTo = [window](const QPoint& position) {
      QMouseEvent move(QEvent::MouseMove, position, window->mapToGlobal(position), Qt::NoButton, Qt::NoButton,
                       Qt::NoModifier);
      QCoreApplication::sendEvent(window, &move);
    };
    enterAt(point);
    QVERIFY(row && !row->property("hovered").toBool());
    moveTo(point);
    QVERIFY(row && !row->property("hovered").toBool());
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point);
    QVERIFY(row && !row->property("hovered").toBool());
    moveTo(point + QPoint(1, 0));
    QTRY_VERIFY(row && row->property("hovered").toBool());
    QVERIFY(workflow.selectedWindow().isEmpty());
    QVERIFY(!capture->isEnabled());
    const auto contentY = list->property("contentY");

    workflow.setWindowSearch("title");
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point);
    for (const auto* title : {"Updated title", "Another title", "Duplicate title"}) {
      auto* handle = registry.handles.at(1);
      ext_foreign_toplevel_handle_v1_send_title(handle, title);
      ext_foreign_toplevel_handle_v1_send_done(handle);
      wl_display_flush_clients(registry.display);
      QTRY_VERIFY(row && row->property("text").toString().startsWith(QString::fromUtf8(title)));
      QCOMPARE(secondRow(), row.data());
      QVERIFY(row->property("hovered").toBool());
      QCOMPARE(list->property("contentY"), contentY);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point);
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    QVERIFY(capture->isEnabled());

    QTRY_VERIFY(list->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_K, Qt::ShiftModifier);
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    QTest::keyClick(window, Qt::Key_K);
    QCOMPARE(workflow.selectedWindow(), QString("first"));
    QTest::keyClick(window, Qt::Key_J, Qt::ShiftModifier);
    QCOMPARE(workflow.selectedWindow(), QString("first"));
    QTest::keyClick(window, Qt::Key_J);
    QCOMPARE(workflow.selectedWindow(), QString("second"));

    if (!cli) {
      workflow.cancelPicker();
      workflow.startCapture();
      QTRY_VERIFY(window->isActive());
      QCOMPARE(workflow.selectedWindow(), QString());
      QVERIFY(!capture->isEnabled());
      QTest::keyClick(window, Qt::Key_Down);
      QCOMPARE(workflow.selectedWindow(), QString("first"));
      QTest::keyClick(window, Qt::Key_Up);
      QCOMPARE(workflow.selectedWindow(), QString("first"));
      workflow.cancelPicker();
      workflow.startCapture();
      QTRY_VERIFY(window->isActive());
      QTest::keyClick(window, Qt::Key_Up);
      QCOMPARE(workflow.selectedWindow(), QString("second"));
      QTest::keyClick(window, Qt::Key_Down);
      QCOMPARE(workflow.selectedWindow(), QString("second"));
      workflow.cancelPicker();
      workflow.startCapture();
      QTRY_VERIFY(window->isActive());
      QCOMPARE(workflow.selectedWindow(), QString());
      QTest::keyClick(window, Qt::Key_Tab);
      QTest::keyClick(window, Qt::Key_J);
      QCOMPARE(workflow.selectedWindow(), QString("first"));
      QTest::keyClick(window, Qt::Key_K);
      QTest::keyClick(window, Qt::Key_K);
      QCOMPARE(workflow.selectedWindow(), QString("first"));
      workflow.cancelPicker();
      workflow.startCapture();
      QTRY_VERIFY(window->isActive());
      QCOMPARE(workflow.selectedWindow(), QString());
      QTest::keyClick(window, Qt::Key_Tab);
      QTest::keyClick(window, Qt::Key_K);
      QCOMPARE(workflow.selectedWindow(), QString("second"));
      QTest::keyClick(window, Qt::Key_J);
      QTest::keyClick(window, Qt::Key_J);
      QCOMPARE(workflow.selectedWindow(), QString("second"));
    }

    registry.addWindow(wl_resource_get_client(registry.windowList), registry.windowList, "third");
    wl_display_flush_clients(registry.display);
    QTRY_COMPARE(list->property("count").toInt(), 3);
    QCOMPARE(workflow.selectedWindow(), QString("second"));

    auto* selectedHandle = registry.handles.at(1);
    registry.closeFirst();
    QTRY_COMPARE(list->property("count").toInt(), 2);
    QCOMPARE(workflow.selectedWindow(), QString("second"));
    ext_foreign_toplevel_handle_v1_send_closed(selectedHandle);
    wl_display_flush_clients(registry.display);
    QTRY_COMPARE(list->property("count").toInt(), 1);
    QCOMPARE(workflow.selectedWindow(), QString());
    QVERIFY(!capture->isEnabled());
    workflow.confirmWindow();
    QCOMPARE(workflow.page(), QString("picker"));

    if (!cli) {
      workflow.cancelPicker();
      workflow.startCapture();
      QTRY_VERIFY(window->isActive());
      const auto thirdRow = [content]() -> QQuickItem* {
        const auto children = content->childItems();
        for (auto* child : children) {
          if (child->property("windowId").toString() == "third") {
            return child;
          }
        }
        return nullptr;
      };
      QTRY_VERIFY(thirdRow());
      auto* remainingRow = thirdRow();
      const auto rowPoint = remainingRow->mapToScene(remainingRow->boundingRect().center()).toPoint();
      enterAt(rowPoint);
      moveTo(rowPoint);
      QVERIFY(!remainingRow->property("hovered").toBool());
      QVERIFY(workflow.selectedWindow().isEmpty());
      QVERIFY(!capture->isEnabled());
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, rowPoint);
      QCOMPARE(workflow.selectedWindow(), QString("third"));
      QVERIFY(capture->isEnabled());

      workflow.cancelPicker();
      workflow.startCapture();
      QTRY_VERIFY(window->isActive());
      auto* cancel = window->findChild<QQuickItem*>("window-picker-cancel");
      QVERIFY(cancel);
      const auto cancelPoint = cancel->mapToScene(cancel->boundingRect().center()).toPoint();
      enterAt(cancelPoint);
      moveTo(cancelPoint);
      QVERIFY(!cancel->property("hovered").toBool());
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, cancelPoint);
      QCOMPARE(workflow.page(), QString("launcher"));
    } else {
      QCOMPARE(workflow.windowSearch(), QString("title"));
      QTest::keyClick(window, Qt::Key_Escape);
      QVERIFY(workflow.windowSearch().isEmpty());
      QTimer::singleShot(0, &workflow, [window] { QTest::keyClick(window, Qt::Key_Escape); });
      QTimer::singleShot(2000, &workflow, [] { QCoreApplication::exit(42); });
      QCOMPARE(QCoreApplication::exec(), 2);
    }
  }

  void cliClipboard_data() {
    QTest::addColumn<bool>("succeed");
    QTest::newRow("copy") << true;
    QTest::newRow("helper failure") << false;
  }

  void cliClipboard() {
    QFETCH(bool, succeed);
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    const QDir directory(helpers.path());
    QVERIFY(writeHelper(directory, "wlr-randr", layout));
    QVERIFY(writeHelper(directory, "grim", grimScript(true)));
    QVERIFY(writeHelper(directory, "wl-copy",
                        succeed ? QByteArray("test \"$*\" = '--type image/png' && /usr/bin/cat > \"$CLIPBOARD_PNG\"")
                                : QByteArray("exit 1")));
    const auto copied = helpers.filePath("clipboard.png");
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("CLIPBOARD_PNG", copied);
    QProcess cli;
    QVERIFY(registry.startCli(cli, {"--target", "screen"}, environment));
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.exitCode(), succeed ? 0 : 1);
    if (succeed) {
      QCOMPARE(QImage(copied).size(), QSize(1, 1));
    } else {
      QVERIFY(cli.readAllStandardError().contains("wl-copy"));
    }
  }

  void configPathsAndValidation() {
    QCOMPARE(configPath(), helpers.filePath("config/holonight-screenshot/config.toml"));
    QCOMPARE(statePath("editor.ini"), helpers.filePath("state/holonight-screenshot/editor.ini"));
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const auto originalHome = qgetenv("HOME");
    const auto restoreHome = qScopeGuard([originalHome] {
      if (originalHome.isNull()) {
        qunsetenv("HOME");
      } else {
        qputenv("HOME", originalHome);
      }
    });
    QVERIFY(qputenv("HOME", home.path().toUtf8()));

    const auto fallbackState = home.filePath(".local/state/holonight-screenshot/editor.ini");
    QSettings state(fallbackState, QSettings::IniFormat);
    state.setValue("last_save_directory", home.path());
    state.sync();
    QCOMPARE(state.status(), QSettings::NoError);

    {
      const auto restoreXdg = qScopeGuard([&] {
        qputenv("XDG_CONFIG_HOME", helpers.filePath("config").toUtf8());
        qputenv("XDG_STATE_HOME", helpers.filePath("state").toUtf8());
      });
      for (const auto& value : {QByteArray(), QByteArray(""), QByteArray("relative")}) {
        if (value.isNull()) {
          qunsetenv("XDG_CONFIG_HOME");
          qunsetenv("XDG_STATE_HOME");
        } else {
          qputenv("XDG_CONFIG_HOME", value);
          qputenv("XDG_STATE_HOME", value);
        }
        QCOMPARE(configPath(), home.filePath(".config/holonight-screenshot/config.toml"));
        QCOMPARE(statePath("editor.ini"), fallbackState);
      }
    }
    QCOMPARE(configPath(), helpers.filePath("config/holonight-screenshot/config.toml"));
    QCOMPARE(statePath("editor.ini"), helpers.filePath("state/holonight-screenshot/editor.ini"));
    const auto defaults = loadConfig();
    QVERIFY(defaults.closeOnRegionCancel && defaults.closeAfterCopy && defaults.closeAfterSave);
    QCOMPARE(defaults.annotations.strokeWidth, 3);
    QCOMPARE(defaults.annotations.textFontSize, 24);
    QCOMPARE(defaults.annotations.textFontWeight, 400);
    QVERIFY(defaults.annotations.textFontFamily.isEmpty());
    QCOMPARE(saveDialogDirectory(helpers.path()), helpers.path());
    QCOMPARE(saveDialogDirectory(helpers.filePath("missing")), saveDialogDirectory({}));

    QVERIFY(writeConfig(R"(
[general]
save_directory = "~/Shots"
close_on_region_cancel = false
close_after_copy = "false"
close_after_save = false
[editor]
stroke_width = 256
text_font_size = 1.0
text_font_weight = 1001
text_font_family = " "
)"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Invalid screenshot setting: .*close_after_copy"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Invalid screenshot setting: .*text_font_size"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Invalid screenshot setting: .*text_font_weight"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Invalid screenshot setting: .*text_font_family"));
    const auto config = loadConfig();
    QCOMPARE(config.saveDirectory, QDir::home().filePath("Shots"));
    QVERIFY(!config.closeOnRegionCancel && config.closeAfterCopy && !config.closeAfterSave);
    QCOMPARE(config.annotations.strokeWidth, 256);
    QCOMPARE(config.annotations.textFontSize, defaults.annotations.textFontSize);
    QCOMPARE(config.annotations.textFontWeight, defaults.annotations.textFontWeight);
    QCOMPARE(config.annotations.textFontFamily, defaults.annotations.textFontFamily);

    QVERIFY(writeConfig("[general]\nclose_after_copy = false\n[editor"));
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Could not parse screenshot config"));
    QVERIFY(loadConfig().closeAfterCopy);
  }

  void editorRestoresGeometry() {
    QWindow window;
    window.setMinimumSize({760, 520});
    Workflow workflow({});
    workflow.showEditorWindow(&window);
    const auto available = window.screen()->availableGeometry().size();
    QCOMPARE(window.size(), QSize(1600, 900).boundedTo(available).expandedTo(window.minimumSize()));

    const QSize normal(770, 530);
    window.resize(normal);
    QSettings settings(statePath("editor.ini"), QSettings::IniFormat);
    QTRY_COMPARE(settings.value("width").toInt(), normal.width());
    QCOMPARE(settings.value("height").toInt(), normal.height());
    window.setWindowState(Qt::WindowMaximized);
    QTRY_VERIFY(settings.value("maximized").toBool());
    QCOMPARE(settings.value("width").toInt(), normal.width());
    window.hide();

    {
      QWindow restored;
      restored.setMinimumSize(window.minimumSize());
      workflow.showEditorWindow(&restored);
      QCOMPARE(restored.windowState(), Qt::WindowMaximized);
    }
    settings.setValue("maximized", false);
    QWindow restored;
    restored.setMinimumSize(window.minimumSize());
    workflow.showEditorWindow(&restored);
    QCOMPARE(restored.size(), normal.boundedTo(available).expandedTo(restored.minimumSize()));
  }

  void editorRemembersToolDefaults() {
    using Tool = EditorDocument::Tool;
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(writeConfig(R"(
[editor]
stroke_width = 12
text_font_family = "DejaVu Sans"
text_font_weight = 650
text_font_size = 36
)"));
    QSettings state(statePath("editor.ini"), QSettings::IniFormat);
    const QSize normal(770, 530);
    state.setValue("width", normal.width());
    state.setValue("height", normal.height());
    state.setValue("maximized", false);
    state.setValue("tools/ellipse/width", 257);
    state.setValue("tools/text/size", "invalid");
    state.setValue("tools/text/italic", "invalid");
    state.setValue("tools/text/family", " ");
    state.setValue("tools/annotationbox/weight", 1001);
    state.setValue("tools/arrow/color", "invalid");
    state.sync();
    QCOMPARE(state.status(), QSettings::NoError);

    QSettings launcherState(statePath("launcher.ini"), QSettings::IniFormat);
    launcherState.setValue("target", "window");
    launcherState.sync();

    QVERIFY(registry.connectInProcess());
    const auto confirmCapture = [](Workflow& workflow) {
      QTRY_COMPARE(workflow.page(), QString("picker"));
      workflow.selectWindow("second");
      QCOMPARE(workflow.selectedWindow(), QString("second"));
      workflow.confirmWindow();
      QTRY_COMPARE(workflow.page(), QString("editor"));
    };
    const auto verifyInitialView = [](EditorDocument* document) {
      QCOMPARE(document->tool(), Tool::Select);
      auto* window = QGuiApplication::focusWindow();
      QVERIFY(window);
      auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
      QVERIFY(zoom);
      QCOMPARE(zoom->property("currentIndex").toInt(), 0);
    };
    const struct {
      Tool tool;
      const char* key = "";
      QVariant value;
    } edits[] = {
        {Tool::Rectangle, "width", 40},
        {Tool::Rectangle, "color", QColor(0xb02020)},
        {Tool::Rectangle, "radius", 0},
        {Tool::Rectangle, "fill", QColor(Qt::transparent)},
        {Tool::Ellipse, "fill", QColor(0x20, 0x30, 0x40, 0x40)},
        {Tool::Line, "width", 9},
        {Tool::Text, "color", QColor(0x1010b0)},
        {Tool::AnnotationBox, "color", QColor(0xb060d0)},
        {Tool::Number, "color", QColor(0x10b010)},
        {Tool::Number, "size", 32},
        {Tool::Number, "square", true},
        {Tool::Blur, "strength", 25},
    };
    const struct {
      Tool tool;
      QString family;
      int weight = 0;
      int size = 0;
    } fonts[] = {
        {Tool::Text, "Saved Text Family", 650, 36},
        {Tool::AnnotationBox, "Saved Box Family", 525, 41},
        {Tool::Number, "Saved Number Family", 715, 32},
    };
    const auto verifyDefaults = [&](EditorDocument* document) {
      for (const auto& edit : edits) {
        document->setTool(edit.tool);
        QCOMPARE(document->properties().value(edit.key), edit.value);
      }
      document->setTool(Tool::Pen);
      QCOMPARE(document->properties().value("width").toInt(), 13);
      document->setTool(Tool::Ellipse);
      QCOMPARE(document->properties().value("width").toInt(), 12);
      document->setTool(Tool::Arrow);
      QCOMPARE(document->properties().value("width").toInt(), 12);
      QCOMPARE(document->properties().value("color").value<QColor>(), QColor(0x8b6dff));
      for (const auto& font : fonts) {
        document->setTool(font.tool);
        QCOMPARE(document->properties().value("family").toString(), font.family);
        QCOMPARE(document->properties().value("weight").toInt(), font.weight);
        QCOMPARE(document->properties().value("italic").toBool(), true);
        QCOMPARE(document->properties().value("size").toInt(), font.size);
      }
    };

    {
      Workflow workflow({});
      workflow.start();
      QTRY_COMPARE(workflow.target(), QString("window"));
      workflow.setOpenEditor(true);
      workflow.startCapture();
      confirmCapture(workflow);
      auto* document = qobject_cast<EditorDocument*>(workflow.document());
      verifyInitialView(document);
      auto* window = QGuiApplication::focusWindow();
      QVERIFY(window);
      QCOMPARE(window->size(), normal.boundedTo(window->screen()->availableGeometry().size()));
      auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
      QVERIFY(zoom);
      QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 5)));

      document->setTool(Tool::Pen);
      auto* width = window->findChild<QQuickItem*>("editor-stroke-width");
      QVERIFY(width && width->isVisible());
      const auto increaseWidth = [&] {
        auto* input = width->property("contentItem").value<QQuickItem*>();
        QVERIFY(input);
        input->forceActiveFocus();
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_Up);
      };
      increaseWidth();
      QCOMPARE(document->properties().value("width").toInt(), 13);
      QCOMPARE(state.value("tools/pen/width").toInt(), 13);

      document->setTool(Tool::Rectangle);
      document->setPropertyValue("fill", QColor(Qt::red));
      for (const auto& edit : edits) {
        document->setTool(edit.tool);
        document->setPropertyValue(edit.key, edit.value);
      }

      document->setTool(Tool::Text);
      QCOMPARE(document->properties().value("family").toString(), QString("DejaVu Sans"));
      QCOMPARE(document->properties().value("weight").toInt(), 650);
      QCOMPARE(document->properties().value("size").toInt(), 36);
      QCOMPARE(document->properties().value("italic").toBool(), false);
      document->setTool(Tool::AnnotationBox);
      QCOMPARE(document->properties().value("weight").toInt(), int(QFont::DemiBold));
      for (const auto& font : fonts) {
        document->setTool(font.tool);
        document->setFontProperties(font.family, font.weight, true, font.size);
      }

      document->setTool(Tool::Number);
      document->begin({0, 0}, 1);
      document->finish({0, 0});
      document->setTool(Tool::Select);
      document->begin({0, 0}, 1);
      document->finish({0, 0});
      QCOMPARE(document->propertyTool(), Tool::Number);
      document->setFontProperties("Selected Number Family", 300, false, 80);
      QCOMPARE(document->properties().value("family").toString(), QString("Selected Number Family"));
      QCOMPARE(state.value("tools/number/family").toString(), QString("Saved Number Family"));

      document->setTool(Tool::Pen);
      document->begin({0, 0}, 1);
      document->finish({0, 0});
      const auto original = document->render();
      document->setTool(Tool::Select);
      document->begin({0, 0}, 1);
      document->finish({0, 0});
      QCOMPARE(document->propertyTool(), Tool::Pen);
      increaseWidth();
      QCOMPARE(document->properties().value("width").toInt(), 14);
      QCOMPARE(state.value("tools/pen/width").toInt(), 13);
      document->undo();
      QCOMPARE(document->render(), original);
      document->begin({0, 0}, 1);
      document->finish({0, 0});
      QCOMPARE(document->propertyTool(), Tool::Pen);
      QCOMPARE(document->properties().value("width").toInt(), 13);
      QCOMPARE(state.value("tools/pen/width").toInt(), 13);
      QCOMPARE(state.value("width").toInt(), normal.width());
      QCOMPARE(state.value("height").toInt(), normal.height());
      QCOMPARE(state.value("maximized"), QVariant(false));

      workflow.closeWindow();
      QCOMPARE(workflow.page(), QString("editor"));
      workflow.discardEditorChanges();
      QCOMPARE(workflow.page(), QString("launcher"));
      workflow.startCapture();
      confirmCapture(workflow);
      verifyInitialView(document);
      verifyDefaults(document);
      QVERIFY(!document->dirty());
      QGuiApplication::focusWindow()->close();
      QTRY_COMPARE(workflow.page(), QString("launcher"));
    }

    QVERIFY(registry.connectInProcess());
    Workflow fresh({.target = CaptureTarget::Screen, .editor = true});
    fresh.start();
    QTRY_COMPARE(fresh.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(fresh.document());
    verifyInitialView(document);
    verifyDefaults(document);
  }

  void editorCloseConfirmation_data() {
    QTest::addColumn<QString>("edit");
    QTest::newRow("committed edit") << QString("committed");
    QTest::newRow("text draft") << QString("text");
    QTest::newRow("crop draft") << QString("crop");
    QTest::newRow("drawing in progress") << QString("drawing");
  }

  void editorCloseConfirmation() {
    QFETCH(QString, edit);
    QTest::failOnWarning(QRegularExpression("qrc:/screenshot/Editor.qml:"));
    Registry registry;
    registry.advertiseWindows(true);
    registry.advertiseCapture();
    QVERIFY(registry.connectInProcess());
    Workflow workflow({});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("launcher"));
    QTRY_COMPARE(workflow.target(), QString("window"));
    workflow.setOpenEditor(true);
    const auto capture = [&] {
      workflow.startCapture();
      QTRY_COMPARE(workflow.page(), QString("picker"));
      workflow.selectWindow("second");
      workflow.confirmWindow();
    };
    capture();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    auto* toolbarClose = window->findChild<QQuickItem*>("editor-close");
    auto* confirmation = window->findChild<QObject*>("editor-close-confirmation");
    auto* keep = window->findChild<QQuickItem*>("editor-keep-editing");
    auto* discard = window->findChild<QQuickItem*>("editor-discard-changes");
    QVERIFY(document && toolbarClose && confirmation && keep && discard);
    QImage fixture(160, 100, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    const auto click = [window](QQuickItem* item) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };

    QQuickItem* input = nullptr;
    if (edit == "crop") {
      document->startCrop();
      document->begin({10, 10}, 0);
      document->finish({80, 60});
    } else {
      document->setTool(edit == "text" ? EditorDocument::Text : EditorDocument::Pen);
      document->begin({0, 0}, 0);
      if (edit != "drawing") {
        document->finish({0, 0});
      }
      if (edit == "text") {
        input = window->findChild<QQuickItem*>("annotation-text-input");
        QVERIFY(input);
        input->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_D);
      }
    }
    const auto rendered = document->render(true);
    const auto crop = document->pendingCrop();
    const auto revision = document->revision();
    auto* previousFocus = window->activeFocusItem();
    QVERIFY(previousFocus);

    click(toolbarClose);
    QTRY_VERIFY(keep->hasActiveFocus());
    window->close();
    QCoreApplication::processEvents();
    QVERIFY(keep->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!confirmation->property("visible").toBool());
    QTRY_COMPARE(window->activeFocusItem(), previousFocus);
    QCOMPARE(document->revision(), revision);
    QCOMPARE(document->render(true), rendered);
    QCOMPARE(document->pendingCrop(), crop);
    if (input) {
      QCOMPARE(input->property("text").toString(), QString("d"));
    }

    window->close();
    QTRY_VERIFY(keep->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(!confirmation->property("visible").toBool());
    QCOMPARE(document->revision(), revision);
    QTRY_COMPARE(window->activeFocusItem(), previousFocus);
    click(toolbarClose);
    QTRY_VERIFY(keep->hasActiveFocus());
    click(discard);
    QTRY_COMPARE(workflow.page(), QString("launcher"));
  }

  void editorTextActions_data() {
    QTest::addColumn<bool>("callout");
    QTest::addColumn<bool>("zoomed");
    QTest::newRow("text-fit") << false << false;
    QTest::newRow("text-200") << false << true;
    QTest::newRow("box-fit") << true << false;
    QTest::newRow("box-200") << true << true;
  }

  void editorTextActions() {
    QFETCH(bool, callout);
    QFETCH(bool, zoomed);
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    auto* input = window->findChild<QQuickItem*>("annotation-text-input");
    auto* context = window->findChild<QQuickItem*>("editor-inspector-context");
    auto* edit = window->findChild<QQuickItem*>("editor-edit-text");
    auto* sidebar = window->findChild<QQuickItem*>("editor-tool-settings");
    QVERIFY(document && canvas && zoom && input && context && edit && sidebar);
    window->resize(zoomed ? QSize(760, 520) : QSize(1400, 820));
    QTRY_COMPARE(window->contentItem()->width(), window->width());
    QImage fixture(260, 240, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    const auto label = [&] { return context->property("text").toString(); };
    const QString hint("Select a mark on the canvas to edit its properties.");
    QCOMPARE(label(), hint);
    QVERIFY(!edit->isVisible());
    const auto originalPalette = QGuiApplication::palette();
    const auto restorePalette = qScopeGuard([&] { QGuiApplication::setPalette(originalPalette); });
    for (const auto background : {Qt::black, Qt::white}) {
      QPalette palette(background);
      palette.setColor(QPalette::PlaceholderText, background == Qt::black ? Qt::lightGray : Qt::darkGray);
      QGuiApplication::setPalette(palette);
      QTRY_COMPARE(context->property("color").value<QColor>(), palette.color(QPalette::PlaceholderText));
      QVERIFY(!window->grabWindow().isNull());
      QVERIFY(context->property("lineCount").toInt() > 1);
      QVERIFY(context->height() >= context->property("contentHeight").toReal());
    }
    document->startCrop();
    QVERIFY(!context->isVisible());
    document->begin({20, 25}, 0);
    document->finish({200, 195});
    document->applyCrop();
    QVERIFY(context->isVisible());
    if (zoomed) {
      QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 7)));
      QTRY_COMPARE(canvas->width(), 360.0);
    }
    document->setTool(callout ? EditorDocument::AnnotationBox : EditorDocument::Text);
    QCOMPARE(label(), QString("Tool defaults"));
    const QPointF center(110, 100);
    document->begin(callout ? QPointF(130, 175) : QPointF(50, 60), 1);
    document->finish(callout ? center : QPointF(170, 140));
    QCOMPARE(label(), QString("Tool defaults"));
    document->commitText("abc");
    const auto committed = document->render();
    document->setTool(EditorDocument::Select);
    QCOMPARE(label(), hint);
    window->grabWindow();
    QCOMPARE(sidebar->width(), 264);
    const auto scene =
        canvas->mapToScene((center - document->crop().topLeft()) * (canvas->width() / document->crop().width()))
            .toPoint();
    QTest::mouseDClick(window, Qt::LeftButton, {}, scene);
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(input->property("text").toString(), QString("abc"));
    QCOMPARE(input->property("cursorPosition").toInt(), 3);
    QCOMPARE(label(), QString("Selected mark"));
    QVERIFY(!edit->isVisible());
    QTest::keyClick(window, Qt::Key_D);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(edit->isVisible());
    QCOMPARE(document->render(), committed);
    workflow.setToolSettingsVisible(false);
    QVERIFY(!context->isVisible());
    workflow.setToolSettingsVisible(true);
    QCOMPARE(label(), QString("Selected mark"));
    window->grabWindow();
    edit->forceActiveFocus(Qt::TabFocusReason);
    QTRY_VERIFY(sidebar->boundingRect().contains(edit->mapRectToItem(sidebar, edit->boundingRect())));
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(input->property("text").toString(), QString("abc"));
    QCOMPARE(input->property("cursorPosition").toInt(), 3);
    QTest::keyClick(window, Qt::Key_D);
    QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
    QTRY_VERIFY(!document->editingText());
    const auto edited = document->render();
    QVERIFY(edited != committed);
    document->undo();
    QCOMPARE(label(), hint);
    QCOMPARE(document->render(), committed);
    document->redo();
    QCOMPARE(label(), hint);
    QCOMPARE(document->render(), edited);
    document->begin(center, 1);
    document->finish(center);
    QCOMPARE(label(), QString("Selected mark"));
    document->deleteSelection();
    QCOMPARE(label(), hint);
    QVERIFY(!edit->isVisible());
  }

  static void checkSelectedSurface(QQuickItem* button) {
    auto* surface = button->property("background").value<QQuickItem*>();
    auto* palette = button->property("palette").value<QObject*>();
    QVERIFY(surface && palette);
    QVERIFY(surface->property("filled").toBool());
    QCOMPARE(surface->property("resting").value<QColor>(), palette->property("accent").value<QColor>());
    const auto ink =
        button->property("ink").isValid() ? button->property("ink") : QQmlProperty::read(button, "icon.color");
    QCOMPARE(ink.value<QColor>(), surface->property("foreground").value<QColor>());
  }

  void editorSidebarToggle() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    const auto options = Options{.target = CaptureTarget::Screen, .editor = true};
    {
      Workflow workflow(options);
      workflow.start();
      QTRY_COMPARE(workflow.page(), QString("editor"));
      QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
      auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
      auto* toggle = window->findChild<QQuickItem*>("editor-tool-settings-toggle");
      auto* sidebar = window->findChild<QQuickItem*>("editor-tool-settings");
      auto* viewport = window->findChild<QQuickItem*>("editor-viewport");
      auto* width = window->findChild<QQuickItem*>("editor-stroke-width");
      auto* save = window->findChild<QQuickItem*>("editor-save");
      auto* close = window->findChild<QQuickItem*>("editor-close");
      auto* document = qobject_cast<EditorDocument*>(workflow.document());
      QVERIFY(toggle && sidebar && viewport && width && save && close && document);
      QVERIFY(sidebar->isVisible());
      QVERIFY(toggle->property("checked").toBool());
      checkSelectedSurface(toggle);
      QCOMPARE(toggle->property("text").toString(), QString("Hide tool settings"));
      QTRY_VERIFY(viewport->width() > 0);
      const auto narrow = viewport->width();
      const auto size = window->size();

      document->setTool(EditorDocument::Pen);
      document->setPropertyValue("width", 12);
      save->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_Tab);
      QTRY_VERIFY(toggle->hasActiveFocus());
      QTest::keyClick(window, Qt::Key_Tab);
      QTRY_VERIFY(close->hasActiveFocus());
      QTest::keyClick(window, Qt::Key_Backtab, Qt::ShiftModifier);
      QTRY_VERIFY(toggle->hasActiveFocus());
      QTest::keyClick(window, Qt::Key_Space);
      QVERIFY(!sidebar->isVisible());
      QVERIFY(!toggle->property("checked").toBool());
      QVERIFY(!width->isVisible());
      QTRY_VERIFY(viewport->width() > narrow);
      QCOMPARE(window->size(), size);
      QCOMPARE(toggle->property("text").toString(), QString("Show tool settings"));
      QCOMPARE(document->tool(), EditorDocument::Pen);
      QVERIFY(!document->dirty());
      QTest::keyClick(window, Qt::Key_Space);
      QVERIFY(sidebar->isVisible());
      QVERIFY(toggle->property("checked").toBool());
      QTRY_COMPARE(viewport->width(), narrow);
      QCOMPARE(width->property("value").toInt(), 12);

      document->begin({0, 0}, 1);
      document->finish({0, 0});
      QTest::keyClick(window, Qt::Key_Space);
      document->setTool(EditorDocument::Select);
      document->begin({0, 0}, 1);
      document->finish({0, 0});
      document->setPropertyValue("width", 24);
      QVERIFY(!sidebar->isVisible());
      QVERIFY(!toggle->property("checked").toBool());
      QTest::keyClick(window, Qt::Key_Space);
      QVERIFY(sidebar->isVisible());
      QVERIFY(toggle->property("checked").toBool());
      QCOMPARE(document->tool(), EditorDocument::Select);
      QCOMPARE(document->propertyTool(), EditorDocument::Pen);
      QCOMPARE(width->property("value").toInt(), 24);
      document->setTool(EditorDocument::Pen);
      QCOMPARE(width->property("value").toInt(), 12);
      QTest::keyClick(window, Qt::Key_Space);
      QVERIFY(!sidebar->isVisible());
      QVERIFY(!toggle->property("checked").toBool());
    }

    QVERIFY(registry.connectInProcess());
    Workflow fresh(options);
    fresh.start();
    QTRY_COMPARE(fresh.page(), QString("editor"));
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = QGuiApplication::focusWindow();
    auto* sidebar = window->findChild<QQuickItem*>("editor-tool-settings");
    auto* toggle = window->findChild<QQuickItem*>("editor-tool-settings-toggle");
    QVERIFY(sidebar && toggle);
    QVERIFY(!sidebar->isVisible());
    QVERIFY(!toggle->property("checked").toBool());
  }

  void editorExportInFlight_data() {
    QTest::addColumn<QString>("scenario");
    for (const auto* name :
         {"unchanged", "view", "undo", "edit", "branch", "draft", "text", "crop", "modal", "failure", "destroy"}) {
      QTest::newRow(name) << QString(name);
    }
  }

  void editorSaveDuringEdit() {
    Notifications notifications;
    QVERIFY(notifications.start());
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    const auto destination = helpers.filePath("snapshot.png");
    Workflow workflow(Options{.path = destination, .target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QVERIFY(document);
    QImage fixture(160, 100, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    fixture.setColorSpace(QColorSpace::DisplayP3);
    document->reset(fixture);
    document->setTool(EditorDocument::Pen);
    document->begin({10, 10}, 1);
    document->finish({30, 30});
    const auto snapshot = document->render();
    QSignalSpy confirmation(&workflow, &Workflow::editorCloseConfirmationRequested);
    workflow.save();
    QVERIFY(workflow.exporting() && workflow.saving());
    // Completion is queued, so the edit precedes it even if the worker has finished writing.
    document->begin({60, 60}, 1);
    document->finish({90, 90});
    QVERIFY(document->render() != snapshot);
    workflow.closeWindow();
    QCOMPARE(confirmation.count(), 0);
    QTRY_VERIFY(!workflow.exporting());
    QCOMPARE(confirmation.count(), 1);
    QVERIFY(document->dirty());
    notifications.check("Screenshot saved", "Changes made during saving are not included.");
    const QImage decoded(destination);
    QCOMPARE(decoded.convertToFormat(snapshot.format()), snapshot);
    QCOMPARE(decoded.colorSpace(), snapshot.colorSpace());
    document->undo();
    QVERIFY(!document->dirty());
  }

  void editorExportInFlight() {
    QFETCH(QString, scenario);
    Notifications notifications;
    QVERIFY(notifications.start());
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QTemporaryDir gate;
    QVERIFY(gate.isValid());
    const auto script = "cd '" + gate.path().toUtf8() +
                        "' || exit 1\n"
                        "/usr/bin/cat > snapshot.png\n"
                        "echo ready >> calls\n"
                        "while [ ! -f release ]; do /usr/bin/sleep 0.01; done\n"
                        "echo finished > done\n";
    QVERIFY(writeHelper(QDir(helpers.path()), "wl-copy", script + (scenario == "failure" ? "exit 1" : "exit 0")));
    QVERIFY(registry.connectInProcess());
    const auto destination = gate.filePath("duplicate.png");
    auto workflow =
        std::make_unique<Workflow>(Options{.path = destination, .target = CaptureTarget::Screen, .editor = true});
    workflow->start();
    QTRY_COMPARE(workflow->page(), QString("editor"));
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* document = qobject_cast<EditorDocument*>(workflow->document());
    auto* copy = window->findChild<QQuickItem*>("editor-copy");
    auto* save = window->findChild<QQuickItem*>("editor-save");
    QVERIFY(copy && save && document);
    const bool navigate = scenario == "edit" || scenario == "view";
    QImage fixture(navigate ? QSize(1200, 900) : QSize(160, 100), QImage::Format_RGB32);
    fixture.fill(Qt::black);
    fixture.setColorSpace(QColorSpace::DisplayP3);
    document->reset(fixture);
    document->setTool(EditorDocument::Pen);
    document->begin({10, 10}, 1);
    document->finish({30, 30});
    const auto snapshot = document->render();
    QSignalSpy confirmation(workflow.get(), &Workflow::editorCloseConfirmationRequested);
    QSignalSpy transitions(workflow.get(), &Workflow::exportingChanged);
    window->resize(navigate ? QSize(760, 520) : QSize(1400, 820));
    QTRY_COMPARE(window->contentItem()->width(), window->width());
    window->grabWindow();
    const auto copyRect = copy->mapRectToScene(copy->boundingRect());
    const auto saveRect = save->mapRectToScene(save->boundingRect());
    workflow->copy();
    QTRY_VERIFY(QFileInfo::exists(gate.filePath("calls")));
    QVERIFY(workflow->exporting());
    if (navigate) {
      auto* viewport = window->findChild<QQuickItem*>("editor-viewport");
      QVERIFY(viewport);
      const auto pos = viewport->mapToScene(viewport->boundingRect().center()).toPoint();
      sendWheel(window, pos, {0, 480});
      const auto x = viewport->property("contentX").toReal();
      QVERIFY(x > 0);
      QTest::mousePress(window, Qt::MiddleButton, {}, pos);
      QTest::mouseMove(window, pos - QPoint(15, 0));
      QTest::mouseRelease(window, Qt::MiddleButton, {}, pos - QPoint(15, 0));
      QCOMPARE(viewport->property("contentX").toReal(), x + 15);
      QCOMPARE(document->render(), snapshot);
    }
    QVERIFY(!workflow->saving());
    window->grabWindow();
    QCOMPARE(copy->property("text").toString(), QString("Copying…"));
    QCOMPARE(save->property("text").toString(), QString("Save"));
    QCOMPARE(copy->mapRectToScene(copy->boundingRect()), copyRect);
    QCOMPARE(save->mapRectToScene(save->boundingRect()), saveRect);
    QVERIFY(copy->width() >= copy->implicitWidth());
    QVERIFY(!document->busy());
    for (auto* button : {copy, save}) {
      QVERIFY(!button->isEnabled());
      QTest::mouseClick(window, Qt::LeftButton, {}, button->mapToScene(button->boundingRect().center()).toPoint());
    }
    QTest::keySequence(window, QKeySequence(QKeySequence::Copy));
    QTest::keySequence(window, QKeySequence(QKeySequence::Save));
    workflow->copy();
    workflow->save();
    if (scenario == "edit" || scenario == "undo" || scenario == "modal") {
      document->begin({60, 60}, 1);
      document->finish({80, 80});
      QVERIFY(document->render() != snapshot);
      if (scenario == "undo") {
        document->undo();
      }
    } else if (scenario == "branch") {
      document->undo();
      document->redo();
      document->undo();
      document->begin({60, 60}, 1);
      document->finish({80, 80});
      QVERIFY(!document->canRedo());
    } else if (scenario == "crop") {
      document->startCrop();
      QVERIFY(document->cropping());
    } else if (scenario == "text") {
      document->setTool(EditorDocument::Text);
      document->begin({60, 60}, 1);
      document->finish({60, 60});
      QVERIFY(document->editingText());
    } else if (scenario == "draft") {
      document->begin({60, 60}, 1);
      QVERIFY(document->busy());
    }
    auto* help = window->findChild<QObject*>("editor-keyboard-help");
    if (scenario == "modal") {
      QVERIFY(help && QMetaObject::invokeMethod(help, "open"));
      QTRY_VERIFY(help->property("visible").toBool());
    }
    if (scenario != "undo" && scenario != "branch" && scenario != "crop" && scenario != "text") {
      workflow->closeWindow();
      workflow->closeWindow();
    }
    QCOMPARE(confirmation.count(), 0);
    QCOMPARE(transitions.count(), 1);
    QFile release(gate.filePath("release"));
    QVERIFY(release.open(QIODevice::WriteOnly));
    if (scenario == "destroy") {
      workflow.reset();
      QVERIFY(QFileInfo::exists(gate.filePath("done")));
      return;
    }
    connect(workflow.get(), &Workflow::exportingChanged, this,
            [&] { QTimer::singleShot(0, workflow.get(), [] { QCoreApplication::exit(42); }); });
    const bool exits = scenario == "unchanged" || scenario == "view" || scenario == "undo";
    QCOMPARE(QCoreApplication::exec(), exits ? 0 : 42);
    QCOMPARE(transitions.count(), 2);
    QVERIFY(!workflow->exporting());
    if (scenario == "failure") {
      notifications.check("Could not copy screenshot", "wl-copy failed to accept the PNG.");
    } else if (scenario == "edit" || scenario == "branch" || scenario == "modal") {
      notifications.check("Screenshot copied", "Changes made during copying are not included.");
    } else {
      notifications.check("Copied to clipboard.");
    }
    QVERIFY(!QFileInfo::exists(destination));
    QFile calls(gate.filePath("calls"));
    QVERIFY(calls.open(QIODevice::ReadOnly));
    QCOMPARE(calls.readAll(), QByteArray("ready\n"));
    const QImage decoded(gate.filePath("snapshot.png"));
    QCOMPARE(decoded.convertToFormat(snapshot.format()), snapshot);
    QCOMPARE(decoded.colorSpace(), snapshot.colorSpace());
    if (scenario == "modal") {
      QCOMPARE(confirmation.count(), 0);
      QVERIFY(QMetaObject::invokeMethod(help, "close"));
      QTRY_COMPARE(confirmation.count(), 1);
    }
    QCOMPARE(confirmation.count(), int(scenario == "edit" || scenario == "draft" || scenario == "modal"));
    if (scenario == "branch") {
      QVERIFY(document->dirty());
      document->undo();
      QVERIFY(document->dirty());
    }
    if (scenario == "edit" || scenario == "failure") {
      QVERIFY(document->dirty());
      document->undo();
      QVERIFY(!document->dirty());
      document->redo();
      QVERIFY(document->dirty());
    }
  }

  void saveDirectoryFallback() {
    QCOMPARE(saveDialogDirectory(helpers.path()), helpers.path());
    const auto defaultDirectory = saveDialogDirectory({});
    QSettings state(statePath("editor.ini"), QSettings::IniFormat);
    QTemporaryDir inaccessible;
    QVERIFY(inaccessible.isValid());
    QVERIFY(QFile::setPermissions(inaccessible.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    for (const auto& path : {QString("."), helpers.filePath("missing"), inaccessible.path()}) {
      state.setValue("last_save_directory", path);
      state.sync();
      QCOMPARE(saveDialogDirectory(helpers.path()), helpers.path());
      QCOMPARE(saveDialogDirectory({}), defaultDirectory);
      QCOMPARE(state.value("last_save_directory").toString(), path);
    }
  }

  void editorOutputLifecycle_data() {
    QTest::addColumn<bool>("save");
    QTest::addColumn<bool>("close");
    QTest::addColumn<QString>("outcome");
    QTest::addColumn<bool>("interactive");
    QTest::newRow("copy closes") << false << true << QString("ok") << false;
    QTest::newRow("copy stays") << false << false << QString("ok") << false;
    QTest::newRow("copy fails") << false << true << QString("error") << false;
    QTest::newRow("save closes") << true << true << QString("ok") << false;
    QTest::newRow("save stays") << true << false << QString("ok") << false;
    QTest::newRow("save fails") << true << true << QString("error") << false;
    QTest::newRow("save dialog canceled") << true << true << QString("cancel") << true;
    QTest::newRow("dialog save") << true << true << QString("ok") << true;
    QTest::newRow("dialog save fails") << true << true << QString("error") << true;
    QTest::newRow("state write fails") << true << true << QString("state error") << true;
  }

  void editorOutputLifecycle() {
    Notifications notifications;
    QVERIFY(notifications.start());
    QFETCH(bool, save);
    QFETCH(bool, close);
    QFETCH(QString, outcome);
    QFETCH(bool, interactive);
    const bool stateError = outcome == "state error";
    const bool success = outcome == "ok" || stateError;
    QTemporaryDir previous;
    QVERIFY(previous.isValid());
    if (stateError) {
      QVERIFY(QDir().mkpath(statePath("editor.ini")));
    } else {
      QSettings state(statePath("editor.ini"), QSettings::IniFormat);
      state.setValue("last_save_directory", previous.path());
      state.sync();
    }
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(writeHelper(QDir(helpers.path()), "wl-copy", outcome == "error" ? "exit 1" : "/usr/bin/cat >/dev/null"));
    const auto config = QString("[general]\nsave_directory = '%1'\nclose_after_copy = %2\nclose_after_save = %2")
                            .arg(helpers.path(), close ? "true" : "false");
    QVERIFY(writeConfig(config.toUtf8()));
    const auto destination =
        save && outcome == "error" ? helpers.filePath("missing/save&test.png") : helpers.filePath("saved.png");
    QString selectedPath = destination;
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.path = interactive ? QString() : destination, .target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    document->setTool(EditorDocument::Pen);
    document->begin({0, 0}, 1);
    document->finish({0, 0});
    const auto rendered = document->render();
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* copyButton = window->findChild<QQuickItem*>("editor-copy");
    auto* saveButton = window->findChild<QQuickItem*>("editor-save");
    QVERIFY(copyButton && saveButton);
    window->grabWindow();
    const auto checkButton = [](QQuickItem* button, const QString& label) {
      QCOMPARE(button->property("text").toString(), label);
      auto* accessible = QAccessible::queryAccessibleInterface(button);
      QVERIFY(accessible);
      QCOMPARE(accessible->text(QAccessible::Name), label);
      QVERIFY(button->width() >= button->implicitWidth());
    };
    const auto idleSave = interactive ? QString("Save…") : QString("Save");
    checkButton(copyButton, "Copy");
    checkButton(saveButton, idleSave);
    QSignalSpy transitions(&workflow, &Workflow::exportingChanged);
    const bool shouldClose = close && success;
    bool dialogDirectoryMatches = false;
    const auto exitWithoutClosing = [] { QCoreApplication::exit(42); };
    connect(&workflow, &Workflow::exportingChanged, &workflow, [&] {
      QCOMPARE(workflow.saving(), workflow.exporting() && save);
      checkButton(copyButton, workflow.exporting() && !save ? "Copying…" : "Copy");
      checkButton(saveButton, workflow.saving() ? QString("Saving…") : idleSave);
      if (!workflow.exporting()) {
        QTimer::singleShot(0, &workflow, exitWithoutClosing);
      }
    });
    if (stateError) {
      QTest::ignoreMessage(QtWarningMsg, QRegularExpression("Could not save last screenshot directory to .*"));
    }
    QTimer watchdog;
    watchdog.setSingleShot(true);
    connect(&watchdog, &QTimer::timeout, this, exitWithoutClosing);
    watchdog.start(2000);
    QTimer::singleShot(0, &workflow, [&] {
      if (interactive) {
        QTimer::singleShot(0, &workflow, [&] {
          if (auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
            QVERIFY(!workflow.exporting());
            checkButton(saveButton, idleSave);
            dialogDirectoryMatches =
                dialog->directory().absolutePath() == (stateError ? helpers.path() : previous.path());
            if (outcome == "cancel") {
              dialog->reject();
            } else {
              dialog->selectFile(destination);
              selectedPath = dialog->selectedFiles().first();
              static_cast<QDialog*>(dialog)->done(QDialog::Accepted);
            }
          }
        });
      }
      save ? workflow.save() : workflow.copy();
      if (!workflow.exporting()) {
        QTimer::singleShot(0, &workflow, exitWithoutClosing);
      }
    });
    QCOMPARE(QCoreApplication::exec(), shouldClose ? 0 : 42);
    QVERIFY(!workflow.exporting());
    QCOMPARE(transitions.count(), outcome == "cancel" ? 0 : 2);
    if (outcome == "cancel") {
      QCOMPARE(notifications.calls.size(), 0);
    } else if (success) {
      notifications.check(save ? "Screenshot saved." : "Copied to clipboard.");
    } else if (save) {
      QTRY_COMPARE(notifications.calls.size(), 1);
      const auto arguments = notifications.calls.first().arguments();
      QCOMPARE(arguments.size(), 8);
      QCOMPARE(arguments.at(3).toString(), QString("Could not save screenshot"));
      const auto prefix = QString("Could not save PNG to %1: ").arg(selectedPath.toHtmlEscaped());
      const auto body = arguments.at(4).toString();
      QVERIFY2(body.startsWith(prefix) && body.size() > prefix.size(), qPrintable(body));
    } else {
      notifications.check("Could not copy screenshot", "wl-copy failed to accept the PNG.");
    }
    QCOMPARE(document->dirty(), !success);
    document->undo();
    QCOMPARE(document->dirty(), success);
    document->redo();
    if (!shouldClose) {
      QCOMPARE(workflow.page(), QString("editor"));
      QCOMPARE(document->render(), rendered);
      QVERIFY(document->canUndo());
    }
    if (save && success) {
      const QImage saved(destination);
      QCOMPARE(saved.size(), rendered.size());
      QCOMPARE(saved.pixelColor(0, 0), rendered.pixelColor(0, 0));
    }
    if (interactive) {
      QVERIFY(dialogDirectoryMatches);
    }
    if (!stateError) {
      const auto expected = interactive && success ? helpers.path() : previous.path();
      const QSettings state(statePath("editor.ini"), QSettings::IniFormat);
      QCOMPARE(state.value("last_save_directory").toString(), expected);
      QCOMPARE(saveDialogDirectory(previous.path()), expected);
    }
  }

  void ctrlUpdatesShapePreviewAndMouseReleaseChoosesGeometry() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<screenshot::EditorDocument*>(workflow.document());
    QVERIFY(document);

    QImage fixture(160, 100, QImage::Format_ARGB32_Premultiplied);
    fixture.fill(Qt::black);
    document->reset(fixture);

    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    QVERIFY(canvas);
    QTRY_VERIFY(canvas->width() > 100 && canvas->height() > 80);

    document->setTool(screenshot::EditorDocument::Rectangle);
    document->setPropertyValue("fill", QColor(Qt::green));
    const auto start = canvas->mapToScene({canvas->width() / 8, canvas->height() / 8}).toPoint();
    const auto end = canvas->mapToScene({canvas->width() * 3 / 8, canvas->height() / 4}).toPoint();
    const QPoint squareInterior(document->view().width() / 4, document->view().height() * 3 / 8);
    const auto original = document->render();
    const auto originalPixel = original.pixelColor(squareInterior);

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, end);
    const auto rectangle = document->render(true);
    QVERIFY(rectangle != original);
    QCOMPARE(rectangle.pixelColor(squareInterior), originalPixel);

    QTest::keyPress(window, Qt::Key_Control);
    const auto square = document->render(true);
    QCOMPARE(square.pixelColor(squareInterior), QColor(Qt::green));
    QTest::keyRelease(window, Qt::Key_Control);
    QCOMPARE(document->render(true), rectangle);
    QCOMPARE(document->render(), original);

    QTest::mouseRelease(window, Qt::LeftButton, Qt::ControlModifier, end);
    QCOMPARE(document->render(), square);

    document->undo();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, end);
    QTest::keyPress(window, Qt::Key_Control);
    QCOMPARE(document->render(true), square);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
    QTest::keyRelease(window, Qt::Key_Control);
    QCOMPARE(document->render(), rectangle);
  }

  void resizeAnnotationsOnZoomedCroppedCanvas() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    using Document = screenshot::EditorDocument;
    auto* document = qobject_cast<Document*>(workflow.document());
    QVERIFY(document);

    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    QVERIFY(canvas && zoom);

    QImage fixture(240, 180, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    document->startCrop();
    document->begin({40, 30}, 1);
    document->finish({190, 135});
    document->applyCrop();
    QCOMPARE(document->crop(), QRect(40, 30, 150, 105));
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 7)));
    QTRY_COMPARE(canvas->width(), 300);

    const auto scene = [&](QPointF source) {
      return canvas->mapToScene((source - document->crop().topLeft()) * 2).toPoint();
    };
    const auto draw = [&](Document::Tool tool, QPointF start, QPointF end) {
      document->setTool(tool);
      document->begin(start, 1);
      document->finish(end);
    };
    draw(Document::Rectangle, {60, 45}, {100, 75});
    draw(Document::Arrow, {110, 55}, {145, 85});
    document->setTool(Document::Select);

    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scene({80, 60}));
    QCOMPARE(document->selectionBox(), QRectF(60, 45, 40, 30));
    const auto corner = scene({100, 75});
    const auto newCorner = scene({112, 87});
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, corner);
    QTest::mouseMove(window, newCorner);
    QCOMPARE(document->selectionBox(), QRectF(60, 45, 52, 42));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, newCorner);

    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scene({124, 67}));
    const QVariantList initialEnds{QPointF(110, 55), QPointF(145, 85)};
    QCOMPARE(document->selectionEndpoints(), initialEnds);
    const auto tip = scene({145, 85});
    const auto newTip = scene({160, 105});
    const QVariantList resizedEnds{QPointF(110, 55), QPointF(160, 105)};
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, tip);
    QTest::mouseMove(window, newTip);
    QCOMPARE(document->selectionEndpoints(), resizedEnds);
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, newTip);
    QCOMPARE(document->selectionEndpoints(), initialEnds);

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, tip);
    QTest::mouseMove(window, newTip);
    QCOMPARE(document->selectionEndpoints(), resizedEnds);
    auto* grabber = window->mouseGrabberItem();
    QVERIFY(grabber);
    grabber->ungrabMouse();
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, newTip);
    QCOMPARE(document->selectionEndpoints(), initialEnds);
    QVERIFY(!document->busy());

    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, tip);
    QTest::mouseMove(window, newTip);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, newTip);
    QCOMPARE(document->selectionEndpoints(), resizedEnds);
    QVERIFY(!document->busy());
  }

  void numberHighlightOnZoomedCroppedCanvas() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(writeConfig("[general]\nclose_after_save = false"));
    const auto destination = helpers.filePath("number-highlight.png");
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.path = destination, .target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<screenshot::EditorDocument*>(workflow.document());
    QVERIFY(document);
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    QVERIFY(canvas && zoom);

    QImage original(200, 140, QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::black);
    document->reset(original);
    document->startCrop();
    document->begin({20, 20}, 0);
    document->finish({170, 120});
    document->applyCrop();
    QCOMPARE(document->view(), QRect(20, 20, 150, 100));
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 7)));
    QCOMPARE(canvas->width(), 300);

    document->setTool(screenshot::EditorDocument::Number);
    document->setPropertyValue("color", QColor(Qt::red));
    const auto start = canvas->mapToScene({220, 100}).toPoint();
    const auto end = canvas->mapToScene({-12, 130}).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, end);
    const auto preview = document->render(true);
    QCOMPARE(document->render(), original.copy(document->view()));
    QCOMPARE(preview.pixelColor(50, 35), QColor(Qt::red));
    QCOMPARE(preview.pixelColor(50, 65), QColor(Qt::red));
    QCOMPARE(preview.pixelColor(50, 50), QColor(Qt::black));
    QCOMPARE(preview.pixelColor(0, 50), QColor(Qt::red));
    QCOMPARE(preview.pixelColor(0, 35), QColor(Qt::black));
    QCOMPARE(preview.pixelColor(115, 50), QColor(87, 0, 0));
    QCOMPARE(preview.pixelColor(120, 50), QColor(Qt::red));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
    QCOMPARE(document->render(), preview);
    workflow.save();
    QTRY_VERIFY(!workflow.exporting());
    const QImage saved(destination);
    QCOMPARE(saved.convertToFormat(preview.format()), document->render(true));

    document->undo();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(6, 0));
    const auto jitter = document->render();
    document->undo();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, start);
    QCOMPARE(document->render(), jitter);
  }

  void canvasNavigation_data() {
    QTest::addColumn<QSize>("size");
    QTest::newRow("portrait") << QSize(760, 520);
    QTest::newRow("landscape") << QSize(1400, 820);
  }

  void canvasNavigation() {
    QFETCH(QSize, size);
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<screenshot::EditorDocument*>(workflow.document());
    QVERIFY(document);

    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* viewport = window->findChild<QQuickItem*>("editor-viewport");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    QVERIFY(canvas && viewport && zoom);
    QTRY_VERIFY(viewport->width() > 200 && viewport->height() > 200);

    const auto offset = [&] {
      return QPointF(viewport->property("contentX").toReal(), viewport->property("contentY").toReal());
    };

    window->resize(size);
    QTRY_COMPARE(window->size(), size);
    QTRY_COMPARE(window->contentItem()->width(), size.width());
    window->grabWindow();
    const auto center = viewport->boundingRect().center();
    const auto scene = [&](QPointF p) { return viewport->mapToScene(p).toPoint(); };
    const auto index = [&] { return zoom->property("currentIndex").toInt(); };
    const auto choose = [&](int i) { QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, i))); };
    const auto scale = [&] { return canvas->width() / document->view().width(); };
    const auto source = [&](QPointF p) {
      return document->view().topLeft() + canvas->mapFromItem(viewport, p) / scale();
    };
    const auto anchored = [&](QPointF p, QPointF before) {
      QVERIFY(QLineF(source(p), before).length() * scale() <= 1);
    };
    const auto pan = [&](QPointF p, QPoint distance) {
      QTest::mousePress(window, Qt::MiddleButton, {}, scene(p));
      QTest::mouseMove(window, scene(p) + distance);
      QTest::mouseRelease(window, Qt::MiddleButton, {}, scene(p) + distance);
    };
    const auto wheel = [&](int angle, QPoint pixel = {}, Qt::KeyboardModifiers mods = Qt::ControlModifier) {
      sendWheel(window, scene(center), {0, angle}, pixel, mods);
    };
    QImage fixture(size.width() < 1000 ? QSize(900, 1500) : QSize(1800, 1100), QImage::Format_RGB32);
    fixture.fill(Qt::black);
    fixture.setPixelColor(fixture.rect().center(), Qt::yellow);
    document->reset(fixture);
    document->startCrop();
    document->begin({40, 30}, 1);
    document->finish({fixture.width() - 40.0, fixture.height() - 30.0});
    document->applyCrop();
    QCOMPARE(document->crop().topLeft(), QPoint(40, 30));
    const auto fit = scale();
    wheel(120);
    QVERIFY(scale() > fit);
    choose(0);
    wheel(-120);
    QVERIFY(scale() < fit);
    choose(5);
    pan(center, {-30, -20});
    for (const auto point : {center, QPointF(4, 4), center * 2 - QPointF(5, 5), center * 0.6}) {
      const auto before = source(point);
      sendWheel(window, scene(point), {0, 120});
      QCOMPARE(index(), 6);
      anchored(point, before);
      sendWheel(window, scene(point), {0, -120});
      anchored(point, before);
    }
    const auto focus = source(center);
    const auto click = [&](const char* name) {
      auto* button = window->findChild<QQuickItem*>(name);
      QVERIFY(button);
      QTest::mouseClick(window, Qt::LeftButton, {}, button->mapToScene(button->boundingRect().center()).toPoint());
    };
    click("editor-zoom-in");
    QCOMPARE(index(), 6);
    anchored(center, focus);
    click("editor-zoom-out");
    QCOMPARE(index(), 5);
    anchored(center, focus);
    choose(7);
    anchored(center, focus);
    for (int i = 0; i < 5; ++i) {
      QTest::keyClick(window, Qt::Key_Plus, Qt::ControlModifier);
      QCOMPARE(index(), 8);
      anchored(center, focus);
      QTest::keyClick(window, Qt::Key_Minus, Qt::ControlModifier);
    }
    anchored(center, focus);
    const auto beforeHorizontal = offset();
    sendWheel(window, scene(center), {120, 0});
    QCOMPARE(index(), 7);
    QCOMPARE(offset(), beforeHorizontal);
    wheel(60, {0, 40});
    wheel(-60);
    QCOMPARE(index(), 7);
    wheel(-60);
    QCOMPARE(index(), 6);
    wheel(0, {0, 20});
    QCOMPARE(index(), 6);
    wheel(0, {0, 20});
    QCOMPARE(index(), 7);
    sendWheel(window, scene(center), {0, 60}, {}, Qt::ControlModifier, Qt::ScrollEnd);
    wheel(60);
    QCOMPARE(index(), 7);
    QTest::keyClick(window, Qt::Key_Control);
    wheel(60);
    QCOMPARE(index(), 7);
    wheel(-60);
    wheel(240);
    QCOMPARE(index(), 9);
    const auto maximum = offset();
    wheel(120);
    sendWheel(window, scene(center), {120, 0});
    QCOMPARE(offset(), maximum);
    QCOMPARE(index(), 9);
    wheel(60);
    wheel(-120, {}, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(offset(), maximum + QPointF(40, 0));
    wheel(60);
    QCOMPARE(index(), 9);
    wheel(-120, {}, Qt::NoModifier);
    QCOMPARE(offset(), maximum + QPointF(40, 40));
    wheel(-120, {}, Qt::ShiftModifier);
    QCOMPARE(offset(), maximum + QPointF(80, 40));
    wheel(-1200);
    QCOMPARE(index(), 1);
    wheel(-120);
    QCOMPARE(index(), 1);
    QCOMPARE(offset(), QPointF());
    QTest::keyClick(window, Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(index(), 0);
    QCOMPARE(offset(), QPointF());
    choose(5);
    const auto original = document->render();
    for (int tool = EditorDocument::Select; tool < EditorDocument::ToolCount; ++tool) {
      document->setTool(tool);
      const auto before = offset();
      pan(center, {-4, -6});
      QCOMPARE(offset(), before + QPointF(4, 6));
      viewport->parentItem()->forceActiveFocus();
      QTest::keyPress(window, Qt::Key_Space);
      auto* drag = window->findChild<QQuickItem*>("editor-pan-drag");
      QVERIFY(drag);
      QCOMPARE(drag->cursor().shape(), Qt::OpenHandCursor);
      QTest::mousePress(window, Qt::LeftButton, {}, scene(center));
      QCOMPARE(drag->cursor().shape(), Qt::ClosedHandCursor);
      QTest::mouseMove(window, scene(center) + QPoint(4, 6));
      QTest::keyRelease(window, Qt::Key_Space);
      QTest::mouseRelease(window, Qt::LeftButton, {}, scene(center) + QPoint(4, 6));
      QCOMPARE(offset(), before);
      QCOMPARE(document->tool(), tool);
      QVERIFY(!document->busy());
      QVERIFY(document->dirty() && document->canUndo() && !document->canRedo());
    }
    QCOMPARE(document->render(), original);
    document->setTool(EditorDocument::Rectangle);
    const auto start = scene(center - QPointF(40, 40));
    const auto end = scene(center + QPointF(40, 40));
    const auto blocked = [&] {
      const auto before = offset();
      wheel(120);
      pan(center, {-10, -10});
      QCOMPARE(index(), 5);
      QCOMPARE(offset(), before);
    };
    QTest::keyPress(window, Qt::Key_Space);
    QTest::mousePress(window, Qt::LeftButton, {}, start);
    QVERIFY(window->mouseGrabberItem());
    window->mouseGrabberItem()->ungrabMouse();
    QTest::mouseMove(window, end);
    QTest::mouseRelease(window, Qt::LeftButton, {}, end);
    QTest::keyRelease(window, Qt::Key_Space);
    QCOMPARE(document->render(), original);
    QVERIFY(!document->busy());
    auto* width = window->findChild<QQuickItem*>("editor-stroke-width");
    QVERIFY(width);
    auto* field = width->property("contentItem").value<QQuickItem*>();
    QVERIFY(field);
    field->forceActiveFocus();
    QTRY_VERIFY(field->hasActiveFocus());
    blocked();
    zoom->forceActiveFocus();
    auto* help = window->findChild<QObject*>("editor-keyboard-help");
    QVERIFY(help && QMetaObject::invokeMethod(help, "open"));
    QTRY_VERIFY(help->property("opened").toBool());
    blocked();
    QVERIFY(QMetaObject::invokeMethod(help, "close"));
    QTRY_VERIFY(!help->property("visible").toBool());
    auto* popup = zoom->property("popup").value<QObject*>();
    QVERIFY(popup && QMetaObject::invokeMethod(popup, "open"));
    QTRY_VERIFY(popup->property("visible").toBool());
    wheel(120);
    QCOMPARE(index(), 5);
    QVERIFY(QMetaObject::invokeMethod(popup, "close"));
    QTRY_VERIFY(!popup->property("visible").toBool());
    document->startCrop();
    blocked();
    document->cancelCrop();
    document->setTool(EditorDocument::Text);
    QTest::mouseClick(window, Qt::LeftButton, {}, start);
    QVERIFY(document->editingText());
    blocked();
    document->cancelText();
    document->setTool(EditorDocument::Rectangle);
    QTest::mousePress(window, Qt::MiddleButton, {}, start);
    auto* grabber = window->mouseGrabberItem();
    QVERIFY(grabber);
    QTest::keyClick(window, Qt::Key_Plus, Qt::ControlModifier);
    wheel(120);
    QCOMPARE(index(), 5);
    QTest::mouseClick(window, Qt::LeftButton, {}, start);
    QVERIFY(!document->busy());
    QCOMPARE(document->render(), original);
    grabber->ungrabMouse();
    const auto interrupted = offset();
    QTest::mouseMove(window, end);
    QTest::mouseRelease(window, Qt::MiddleButton, {}, end);
    QCOMPARE(offset(), interrupted);
    QTest::mousePress(window, Qt::LeftButton, {}, start);
    QTest::mouseMove(window, end);
    QVERIFY(document->busy());
    wheel(120);
    QCOMPARE(index(), 5);
    QTest::mouseRelease(window, Qt::LeftButton, {}, end);
    document->setTool(EditorDocument::Select);
    QTest::mouseClick(window, Qt::LeftButton, {}, scene(center));
    const auto selection = document->selectionBox();
    QVERIFY(!selection.isEmpty());
    const auto marked = document->render();
    for (const auto point : {center, center - QPointF(40, 40)}) {
      const auto before = offset();
      pan(point, {-10, -10});
      QCOMPARE(offset(), before + QPointF(10, 10));
      pan(point - QPointF(10, 10), {10, 10});
      QCOMPARE(document->selectionBox(), selection);
      QCOMPARE(document->render(), marked);
      QTest::mousePress(window, Qt::LeftButton, {}, scene(point));
      QVERIFY(document->busy());
      wheel(120);
      QTest::mouseClick(window, Qt::MiddleButton, {}, scene(point));
      QVERIFY(document->busy());
      QCOMPARE(offset(), before);
      QCOMPARE(index(), 5);
      QTest::mouseRelease(window, Qt::LeftButton, {}, scene(point));
    }
    document->undo();
    QCOMPARE(document->render(), original);
    QVERIFY(document->canRedo());
    for (int i = 0; i < 8; ++i) pan(center, {150, 200});
    QCOMPARE(offset(), QPointF());
    for (int i = 0; i < 8; ++i) pan(center, {-150, -200});
    QCOMPARE(offset(), QPointF(canvas->width() - viewport->width(), canvas->height() - viewport->height()));

    QImage wide(qRound(viewport->width()) * 2, qRound(viewport->height() * 0.8), QImage::Format_RGB32);
    wide.fill(Qt::black);
    document->reset(wide);
    choose(0);
    QCOMPARE(scale(), 0.5);
    wheel(-120);
    QCOMPARE(scale(), 0.25);
    choose(0);
    wheel(120);
    QCOMPARE(scale(), 0.75);
    choose(5);
    pan({center.x(), 3}, {-25, -25});
    QCOMPARE(offset(), QPointF(center.x() + 25, 0));
    sendWheel(window, scene({center.x(), 3}), {0, 120});
    QCOMPARE(index(), 6);
    QCOMPARE(offset().y(), 0);
    QVERIFY(!document->dirty() && !document->canUndo());
    for (const int w : {1, qCeil(viewport->width()) * 9}) {
      QImage strip(w, 1, QImage::Format_RGB32);
      strip.fill(Qt::black);
      document->reset(strip);
      choose(0);
      wheel(w == 1 ? 120 : -120);
      QCOMPARE(index(), 0);
      wheel(w == 1 ? -120 : 120);
      QCOMPARE(index(), w == 1 ? 9 : 1);
    }
  }

  void selectPansZoomedEditor() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<screenshot::EditorDocument*>(workflow.document());
    QVERIFY(document);

    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* viewport = window->findChild<QQuickItem*>("editor-viewport");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    QVERIFY(canvas && viewport && zoom);
    QTRY_VERIFY(viewport->width() > 200 && viewport->height() > 200);

    const auto offset = [&] {
      return QPointF(viewport->property("contentX").toReal(), viewport->property("contentY").toReal());
    };
    const auto drag = [&](QPointF start, QPoint delta) {
      const auto from = viewport->mapToScene(start).toPoint();
      QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
      QTest::mouseMove(window, from + delta / 2);
      QTest::mouseMove(window, from + delta);
      QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + delta);
    };
    const auto key = [&](Qt::Key direction) { QTest::keyClick(window, direction); };

    QImage fixture(qCeil(viewport->width()) + 400, qCeil(viewport->height()) + 300, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 5)));
    QCOMPARE(canvas->width(), fixture.width());
    QCOMPARE(offset(), QPointF(200, 150));
    drag({170, 170}, {220, 170});
    QCOMPARE(offset(), QPointF());
    drag({170, 170}, {-60, -80});
    QCOMPARE(offset(), QPointF(60, 80));
    drag({110, 90}, {20, 10});
    QCOMPARE(offset(), QPointF(40, 70));

    key(Qt::Key_Right);
    key(Qt::Key_Down);
    QCOMPARE(offset(), QPointF(80, 110));
    key(Qt::Key_Left);
    key(Qt::Key_Up);
    QCOMPARE(offset(), QPointF(40, 70));
    key(Qt::Key_L);
    key(Qt::Key_J);
    QCOMPARE(offset(), QPointF(80, 110));
    key(Qt::Key_H);
    key(Qt::Key_K);
    QCOMPARE(offset(), QPointF(40, 70));
    QVERIFY(!document->canUndo());
    QVERIFY(!document->canRedo());
    QCOMPARE(document->render(), fixture);

    zoom->forceActiveFocus();
    key(Qt::Key_Down);
    QCOMPARE(zoom->property("currentIndex").toInt(), 6);
    QCOMPARE(offset(), QPointF(40, 70) * 1.5 + viewport->boundingRect().center() * 0.5);
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 5)));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, viewport->mapToScene({170, 170}).toPoint());

    for (int i = 0; i < 20; ++i) {
      key(Qt::Key_Right);
      key(Qt::Key_J);
    }
    QCOMPARE(offset(), QPointF(canvas->width() - viewport->width(), canvas->height() - viewport->height()));
    for (int i = 0; i < 20; ++i) {
      key(Qt::Key_H);
      key(Qt::Key_Up);
    }
    QCOMPARE(offset(), QPointF(0, 0));

    document->setTool(screenshot::EditorDocument::Rectangle);
    document->begin({70, 70}, 6);
    document->finish({110, 110});
    document->setTool(screenshot::EditorDocument::Select);
    const auto marked = document->render();
    QVERIFY(document->canUndo());
    const auto markCenter = viewport->mapFromItem(canvas, {90, 90});
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, viewport->mapToScene(markCenter).toPoint());
    const auto selected = document->selection();
    QVERIFY(!selected.isEmpty());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, viewport->mapToScene({170, 170}).toPoint());
    QVERIFY(document->selection().isEmpty());
    drag(markCenter, {30, 20});
    QCOMPARE(offset(), QPointF(0, 0));
    QCOMPARE(document->selection(), selected.translated(30, 20));
    QVERIFY(document->render() != marked);
    document->undo();
    QCOMPARE(document->render(), marked);
    drag({180, 170}, {-40, -40});
    QVERIFY(document->canUndo() && document->canRedo());
    QCOMPARE(document->render(), marked);

    QImage wide(fixture.width(), qFloor(viewport->height() / 2), QImage::Format_RGB32);
    wide.fill(Qt::black);
    document->reset(wide);
    QCOMPARE(offset(), QPointF(40, 0));
    QCOMPARE(canvas->y(), (viewport->height() - canvas->height()) / 2);
    key(Qt::Key_Down);
    key(Qt::Key_Right);
    QCOMPARE(offset(), QPointF(80, 0));
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 0)));
    QCOMPARE(offset(), QPointF(0, 0));
    QCOMPARE(canvas->width(), viewport->width());

    QTest::keyClick(window, Qt::Key_L, Qt::ShiftModifier);
    QCOMPARE(document->tool(), EditorDocument::Line);
  }

  void editorCanvasIndicators() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QVERIFY(document);
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    window->resize(window->minimumSize());

    auto* viewport = window->findChild<QQuickItem*>("editor-viewport");
    auto* raster = window->findChild<QQuickItem*>("editor-canvas");
    auto* outline = window->findChild<QQuickItem*>("editor-outline");
    auto* guides = window->findChild<QQuickItem*>("editor-show-guides");
    auto* grid = window->findChild<QQuickItem*>("editor-guide-grid");
    QVERIFY(viewport && raster && outline && guides && grid);
    auto* canvas = viewport->parentItem();
    auto* palette = canvas->property("palette").value<QObject*>();
    QVERIFY(palette);
    const QColor blue("#1745ac");
    const QColor yellow("#ffe028");
    QVERIFY(palette->setProperty("highlight", QColor(Qt::green)));
    QVERIFY(palette->setProperty("accent", blue));
    const auto handle = [&](const QString& name) -> QQuickItem* {
      QList<QQuickItem*> items{raster};
      while (!items.isEmpty()) {
        auto* item = items.takeLast();
        if (item->isVisible() && item->objectName() == name) return item;
        items.append(item->childItems());
      }
      return nullptr;
    };
    const auto checkOutline = [&](QColor accent, QColor edge) {
      QVERIFY(outline->isVisible());
      const auto frame = window->grabWindow();
      const QRectF strip(10, -2, 12, 5);
      QVERIFY(containsInk(frame, outline, strip, accent));
      QVERIFY(containsInk(frame, outline, strip, edge));
    };
    QImage fixture(320, 240, QImage::Format_RGB32);
    QVERIFY(canvas->setProperty("zoomIndex", 5));
    for (const QColor& background : {QColor(Qt::black), QColor(Qt::white), blue, yellow, QColor(Qt::red)}) {
      fixture.fill(background);
      document->reset(fixture);
      document->startCrop();
      document->begin({20, 20}, 1);
      document->finish({290, 200});
      const auto crop = document->pendingCrop();
      QVERIFY(guides->setProperty("checked", true));
      QVERIFY(grid->isVisible());
      QCOMPARE(grid->position(), crop.topLeft());
      QCOMPARE(grid->size(), crop.size());
      checkOutline(blue, Qt::white);
      if (background == Qt::red) {
        const auto frame = window->grabWindow();
        // Adjacent 60% black and white lines over the red fixture.
        for (const QRectF strip : {QRectF(89, 10, 4, 10), QRectF(10, 119, 10, 4)}) {
          QVERIFY(containsInk(frame, grid, strip, QColor(102, 0, 0)));
          QVERIFY(containsInk(frame, grid, strip, QColor(255, 153, 153)));
        }
      }
      QVERIFY(palette->setProperty("accent", yellow));
      checkOutline(yellow, Qt::black);
      QCOMPARE(document->pendingCrop(), crop);
      QCOMPARE(document->render(), fixture);
      document->cancelCrop();
      QCOMPARE(grid->position(), QPointF());
      QCOMPARE(grid->size(), raster->size());
      QVERIFY(guides->setProperty("checked", false));
      QVERIFY(palette->setProperty("accent", blue));
      QCOMPARE(document->render(), fixture);
    }

    const auto select = [&](EditorDocument::Tool tool) {
      document->reset(fixture);
      document->setTool(tool);
      document->begin({40, 40}, 1);
      document->finish({240, 160});
      document->setTool(EditorDocument::Select);
      document->begin({140, 100}, 1);
      document->finish({140, 100});
    };
    for (auto tool : {EditorDocument::Line, EditorDocument::Arrow, EditorDocument::Rectangle}) {
      select(tool);
      const auto exported = document->render();
      const auto selection = document->selectionBox();
      const auto endpoints = document->selectionEndpoints();
      const auto box = tool == EditorDocument::Rectangle;
      if (box) checkOutline(blue, Qt::white);
      auto* target = handle(box ? "annotation-box-handle-3" : "annotation-endpoint-handle-0");
      QVERIFY(target);
      for (int zoom : {0, 1, 5, 9}) {
        QVERIFY(canvas->setProperty("zoomIndex", zoom));
        if (zoom == 9) {
          viewport->setProperty("contentX", 80);
          viewport->setProperty("contentY", 60);
        }
        const auto scroll = viewport->property("contentX");
        const auto position = target->mapToScene({4, 4});
        QVERIFY(palette->setProperty("accent", yellow));
        QCOMPARE(target->size(), QSizeF(8, 8));
        QCOMPARE(target->mapToScene({4, 4}), position);
        QCOMPARE(viewport->property("contentX"), scroll);
        QCOMPARE(canvas->property("zoomIndex").toInt(), zoom);
        QCOMPARE(document->selectionBox(), selection);
        QCOMPARE(document->selectionEndpoints(), endpoints);
        const auto frame = window->grabWindow();
        QVERIFY(containsInk(frame, target, {2, 2, 4, 4}, yellow));
        QVERIFY(containsInk(frame, target, target->boundingRect(), Qt::black));
        QVERIFY(palette->setProperty("accent", blue));
        QCOMPARE(document->render(), exported);
      }
    }

    canvas->setProperty("zoomIndex", 5);
    document->reset(fixture);
    document->setTool(EditorDocument::Text);
    document->begin({40, 40}, 1);
    document->finish({40, 40});
    auto* input = window->findChild<QQuickItem*>("annotation-text-input");
    QVERIFY(input);
    QTRY_VERIFY(input->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_A);
    checkOutline(blue, Qt::white);
    QVERIFY(palette->setProperty("accent", yellow));
    checkOutline(yellow, Qt::black);
    QCOMPARE(input->property("text").toString(), QString("a"));
    QVERIFY(input->hasActiveFocus());
    QCOMPARE(document->render(), fixture);
    QVERIFY(palette->setProperty("accent", QColor(Qt::transparent)));
    QCOMPARE(QQmlProperty::read(outline, "border.color").value<QColor>(), QColor(Qt::transparent));
  }

  void editorColorDialogEditsSelectionAndRestoresFocus() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QVERIFY(document);
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    window->resize(window->minimumSize());

    QImage fixture(100, 100, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    document->setTool(EditorDocument::Rectangle);
    QTRY_COMPARE(window->size(), QSize(760, 520));
    auto* sidebar = window->findChild<QQuickItem*>("editor-tool-settings");
    auto* stroke = window->findChild<QQuickItem*>("editor-swatch-color");
    auto* fill = window->findChild<QQuickItem*>("editor-swatch-fill");
    auto* dialog = window->findChild<QObject*>("editor-color-dialog");
    QVERIFY(sidebar && stroke && fill && dialog);

    const auto swatchButton = [&](const QString& name) {
      const auto grids = sidebar->findChildren<QQuickItem*>();
      for (auto* grid : grids) {
        const auto buttons = grid->childItems();
        for (auto* button : buttons) {
          if (button->objectName() == name) {
            return button;
          }
        }
      }
      return static_cast<QQuickItem*>(nullptr);
    };
    const auto preset = [&](const QString& key, const QString& color) {
      return swatchButton("editor-color-preset-" + key + "-" + color);
    };
    auto* clear = swatchButton("editor-clear-fill");
    QVERIFY(clear);
    auto* cyanStroke = preset("color", "#00ffff");
    auto* redStroke = preset("color", "#ff0000");
    auto* yellowFill = preset("fill", "#ffff00");
    QVERIFY(cyanStroke && redStroke && yellowFill);

    const auto fits = [&](QQuickItem* item) {
      return item->isVisible() && sidebar->contains(item->mapToItem(sidebar, {0, 0})) &&
             sidebar->contains(item->mapToItem(sidebar, {item->width(), item->height()}));
    };
    // Settle the offscreen layout before mapping clicks after the resize.
    QVERIFY(!window->grabWindow().isNull());
    QTRY_VERIFY(fits(clear) && fits(stroke) && fits(fill));
    QCOMPARE(sidebar->width(), 264);
    const auto luminance = [](QColor c) {
      const auto linear = [](double channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
      };
      return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    for (const QString& key : {QString("fill"), QString("color")}) {
      for (const QString& color : {QString("#000000"), QString("#ffffff"), QString("#ff0000"), QString("#ffff00"),
                                   QString("#00ffff"), QString("#c178f1")}) {
        auto* button = preset(key, color);
        QVERIFY(button);
        QVERIFY(fits(button));
        auto* background = button->property("background").value<QQuickItem*>();
        QVERIFY(background);
        const auto diameter = std::min(button->width(), button->height());
        QCOMPARE(background->size(), QSizeF(diameter, diameter));
        QCOMPARE(background->property("radius").toReal(), diameter / 2);
        const auto center = background->mapToItem(button, background->boundingRect().center());
        QVERIFY(QLineF(center, button->boundingRect().center()).length() <= 0.5);
        auto* check = button->findChild<QQuickItem*>("preset-check");
        QVERIFY(check);
        const auto ink = luminance(check->property("color").value<QColor>());
        const auto sample = luminance(QColor(color));
        QVERIFY((std::max(ink, sample) + 0.05) / (std::min(ink, sample) + 0.05) >= 4.5);
        QCOMPARE(button->mapToScene({0, 0}).y(), (key == "fill" ? clear : cyanStroke)->mapToScene({0, 0}).y());
      }
    }

    const auto click = [&](QQuickItem* item) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    const auto color = [&](const QString& key) { return document->properties().value(key).value<QColor>(); };
    const auto selected = [](QQuickItem* item) { return item->property("selected").toBool(); };
    click(cyanStroke);
    QCOMPARE(color("color"), QColor(Qt::cyan));
    QVERIFY(selected(cyanStroke));
    QCOMPARE(color("fill"), QColor(Qt::transparent));
    click(redStroke);
    QCOMPARE(color("color"), QColor(Qt::red));
    QVERIFY(selected(redStroke));
    QVERIFY(!selected(cyanStroke));
    auto* surface = redStroke->property("background").value<QQuickItem*>();
    QVERIFY(surface);
    auto* ring = surface->findChild<QQuickItem*>("interaction-focus");
    auto* selection = surface->findChild<QQuickItem*>("preset-selection");
    QVERIFY(ring && selection);
    QVERIFY(!ring->isVisible());
    stroke->forceActiveFocus();
    redStroke->forceActiveFocus(Qt::TabFocusReason);
    QVERIFY(ring->isVisible());
    const auto center = redStroke->mapToScene(redStroke->boundingRect().center()).toPoint();
    QEnterEvent enter(center, center, window->mapToGlobal(center));
    QCoreApplication::sendEvent(window, &enter);
    QTest::mouseMove(window, center + QPoint(1, 0));
    QTRY_VERIFY(redStroke->property("hovered").toBool());
    const auto hover = surface->property("color");
    QVERIFY(hover.value<QColor>().alpha() > 0);
    QTest::keyPress(window, Qt::Key_Space);
    QVERIFY(surface->property("color") != hover);
    QVERIFY(ring->isVisible());
    redStroke->setEnabled(false);
    QVERIFY(!ring->isVisible());
    QVERIFY(selected(redStroke));
    QCOMPARE(QQmlProperty::read(selection, "border.width").toInt(), 0);
    QCOMPARE(surface->property("color").value<QColor>(), QColor(Qt::transparent));
    redStroke->setEnabled(true);
    QTest::keyRelease(window, Qt::Key_Space);

    document->begin({15, 15}, 1);
    document->finish({60, 60});
    document->setTool(EditorDocument::Select);
    const auto selectRectangle = [&] {
      document->begin({30, 30}, 1);
      document->finish({30, 30});
    };
    selectRectangle();
    QCOMPARE(document->propertyTool(), EditorDocument::Rectangle);
    const auto original = document->render();
    QVERIFY(selected(redStroke));
    QCOMPARE(fill->property("text").toString(), QString("No fill"));

    const auto typeHex = [&](const QString& text) {
      QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
      for (const auto character : text) {
        QTest::keyClick(window, character.toLatin1());
      }
    };
    const auto visible = [&] { return dialog->property("visible").toBool(); };

    const auto openSwatch = [&](QQuickItem* swatch) {
      swatch->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_Space);
    };

    openSwatch(stroke);
    QTRY_VERIFY(visible());
    auto* hex = dialog->findChild<QQuickItem*>("editor-color-hex");
    auto* ok = dialog->findChild<QQuickItem*>("editor-color-ok");
    auto* cancel = dialog->findChild<QQuickItem*>("editor-color-cancel");
    QVERIFY(hex && ok && cancel);
    QTRY_VERIFY(hex->hasActiveFocus());
    QCOMPARE(hex->property("text").toString(), QString("#FF0000"));
    auto* marker = dialog->findChild<QQuickItem*>("editor-hsv-marker");
    auto* preview = dialog->findChild<QQuickItem*>("editor-draft-sample");
    QVERIFY(marker && preview);
    QCOMPARE(marker->size(), QSizeF(12, 12));
    for (const auto* value : {"#0000ff", "#ffff00", "#000000", "#ffffff", "#808080"}) {
      typeHex(value);
      const auto frame = window->grabWindow();
      QVERIFY(containsInk(frame, marker, marker->boundingRect(), Qt::black, 24));
      QVERIFY(containsInk(frame, marker, marker->boundingRect(), Qt::white, 24));
      QVERIFY(containsInk(frame, marker, {5, 5, 2, 2}, QColor(value)));
    }
    typeHex("#xyz");
    QTest::keyClick(window, Qt::Key_Return);
    QTest::keyClick(window, Qt::Key_Enter, Qt::ControlModifier);
    QVERIFY(visible());
    QCOMPARE(hex->property("text").toString(), QString("#xyz"));
    QVERIFY(!ok->isEnabled());
    click(ok);
    QVERIFY(visible());
    QTest::keyClick(window, Qt::Key_U, Qt::ControlModifier);
    QCOMPARE(document->render(), original);
    typeHex("#0000ff");
    QVERIFY(ok->isEnabled());
    click(cancel);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(stroke->hasActiveFocus());
    QCOMPARE(document->render(), original);

    openSwatch(fill);
    QTRY_VERIFY(visible());
    QTRY_VERIFY(hex->hasActiveFocus());
    QCOMPARE(hex->property("text").toString(), QString("#FF0000"));
    typeHex("#80ffff00");
    QCOMPARE(preview->property("color").value<QColor>(), QColor(255, 255, 0, 128));
    QVERIFY(ok->isEnabled());
    QCOMPARE(document->render(), original);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(fill->hasActiveFocus());
    QCOMPARE(document->properties().value("fill").value<QColor>(), QColor(255, 255, 0, 128));
    QCOMPARE(document->render().pixelColor(30, 30), QColor(128, 128, 0));
    QCOMPARE(fill->property("text").toString(), QString("#80FFFF00"));
    QVERIFY(!selected(yellowFill));
    QVERIFY(selected(redStroke));
    QTest::keyClick(window, Qt::Key_U, Qt::ControlModifier);
    QCOMPARE(document->render(), original);
    document->begin({30, 30}, 1);
    document->finish({30, 30});
    QCOMPARE(document->propertyTool(), EditorDocument::Rectangle);

    openSwatch(stroke);
    QTRY_VERIFY(visible());
    QTRY_VERIFY(hex->hasActiveFocus());
    typeHex("#0000ff");
    cancel->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Delete);
    QTest::keyClick(window, Qt::Key_P);
    QCOMPARE(document->render(), original);
    QCOMPARE(document->tool(), EditorDocument::Select);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(stroke->hasActiveFocus());
    QCOMPARE(document->properties().value("color").value<QColor>(), QColor(Qt::red));
    openSwatch(stroke);
    QTRY_VERIFY(visible());
    auto* controls = dialog->findChild<QQuickItem*>("editor-color-controls");
    QVERIFY(controls);
    QVERIFY(controls->height() > 0);
    const auto focusByTab = [&](const QString& name) {
      for (int i = 0; i < 30; ++i) {
        const auto* focused = window->activeFocusItem();
        if (focused && focused->objectName() == name) {
          return true;
        }
        QTest::keyClick(window, Qt::Key_Tab);
      }
      return false;
    };
    const QRectF applyBounds(ok->mapToScene({0, 0}), QSizeF(ok->width(), ok->height()));
    QVERIFY(QRectF(QPointF(), window->size()).contains(applyBounds));
    QVERIFY(applyBounds.right() < stroke->mapToScene({0, 0}).x());
    QVERIFY(focusByTab(cancel->objectName()));
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(stroke->hasActiveFocus());
    QCOMPARE(document->render(), original);

    fill->forceActiveFocus();
    QVERIFY(focusByTab(yellowFill->objectName()));
    QVERIFY(yellowFill->property("visualFocus").toBool());
    QTest::keyClick(window, Qt::Key_Space);
    QVERIFY(!visible());
    QCOMPARE(color("fill"), QColor(Qt::yellow));
    QCOMPARE(color("color"), QColor(Qt::red));
    QCOMPARE(document->render().pixelColor(30, 30), QColor(Qt::yellow));
    QVERIFY(selected(yellowFill));
    QCOMPARE(fill->property("text").toString(), QString("#FFFF00"));
    QVERIFY(selected(redStroke));

    click(clear);
    QCOMPARE(color("fill"), QColor(Qt::transparent));
    QCOMPARE(document->render(), original);
    QVERIFY(!selected(yellowFill));
    QCOMPARE(fill->property("text").toString(), QString("No fill"));
    QVERIFY(selected(redStroke));

    document->undo();
    selectRectangle();
    QVERIFY(selected(yellowFill));
    document->redo();
    selectRectangle();
    QVERIFY(!selected(yellowFill));
    QCOMPARE(fill->property("text").toString(), QString("No fill"));
    QVERIFY(selected(redStroke));

    document->setTool(EditorDocument::Line);
    QVERIFY(!fill->isVisible());
    document->setTool(EditorDocument::Rectangle);
    QVERIFY(fill->isVisible());
    QVERIFY(selected(redStroke));
    QCOMPARE(color("fill"), QColor(Qt::transparent));

    document->setTool(EditorDocument::Line);
    openSwatch(stroke);
    QTRY_VERIFY(hex->hasActiveFocus());
    QCOMPARE(dialog->property("recentColors").value<QList<QColor>>(), QList<QColor>{QColor(255, 255, 0, 128)});
    auto* opacity = dialog->findChild<QQuickItem*>("editor-color-opacity");
    QVERIFY(opacity);
    opacity->forceActiveFocus();
    typeHex("101");
    QVERIFY(!ok->isEnabled());
    hex->forceActiveFocus();
    typeHex("#123456");
    QVERIFY(ok->isEnabled());
    const auto lineDefault = color("color");
    auto* width = window->findChild<QQuickItem*>("editor-stroke-width");
    QVERIFY(width);
    const QPoint spinPoint = width->mapToScene({width->width() / 2, width->height() / 2}).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, spinPoint);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(width->hasActiveFocus());
    QCOMPARE(color("color"), lineDefault);

    openSwatch(stroke);
    QTRY_VERIFY(hex->hasActiveFocus());
    QVERIFY(focusByTab("editor-color-recent-0"));
    auto* recent = window->activeFocusItem();
    auto* sample = recent->findChild<QQuickItem*>("editor-recent-sample");
    QVERIFY(sample);
    const auto draft = dialog->property("draft");
    const auto originalPalette = QGuiApplication::palette();
    const auto restore = qScopeGuard([&] { QGuiApplication::setPalette(originalPalette); });
    QPalette changed(Qt::darkGray);
    changed.setColor(QPalette::Accent, Qt::yellow);
    QGuiApplication::setPalette(changed);
    QVERIFY(!window->grabWindow().isNull());
    QCOMPARE(window->activeFocusItem(), recent);
    QCOMPARE(dialog->property("draft"), draft);
    QCOMPARE(sample->property("color").value<QColor>(), QColor(255, 255, 0, 128));
    QTest::keyClick(window, Qt::Key_Space);
    QCOMPARE(hex->property("text").toString(), QString("#80FFFF00"));
    QCOMPARE(color("color"), lineDefault);
    QTest::keyClick(window, Qt::Key_Enter, Qt::ControlModifier);
    QTRY_VERIFY(!visible());
    QCOMPARE(color("color"), QColor(255, 255, 0, 128));
    QSettings saved(statePath("editor.ini"), QSettings::IniFormat);
    QCOMPARE(saved.value("tools/line/color").value<QColor>(), color("color"));

    openSwatch(stroke);
    QTRY_VERIFY(visible());
    QVERIFY(focusByTab("editor-color-opacity"));
    typeHex("101");
    QTest::keyClick(window, Qt::Key_Return);
    QVERIFY(visible());
    typeHex("100");
    QTest::keyClick(window, Qt::Key_Enter);
    QTRY_VERIFY(stroke->hasActiveFocus());
    QCOMPARE(color("color"), QColor(Qt::yellow));

    openSwatch(stroke);
    QTRY_VERIFY(hex->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Backtab);
    auto* mode = dialog->findChild<QQuickItem*>("editor-color-mode");
    QVERIFY(mode && mode->hasActiveFocus());
    auto* formats = mode->property("popup").value<QObject*>();
    QVERIFY(formats);
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(formats->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!formats->property("visible").toBool());
    QVERIFY(visible());
    QVERIFY(focusByTab("editor-color-channel-0"));
    typeHex("256");
    QTest::keyClick(window, Qt::Key_Return);
    QVERIFY(visible());
    typeHex("0");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(stroke->hasActiveFocus());
    QCOMPARE(color("color"), QColor(Qt::green));

    openSwatch(stroke);
    QTRY_VERIFY(visible());
    workflow.setToolSettingsVisible(false);
    QTRY_VERIFY(!visible());
    QVERIFY(!stroke->isVisible());
    workflow.setToolSettingsVisible(true);

    openSwatch(stroke);
    QTRY_VERIFY(visible());
    document->reset(fixture);
    QTRY_VERIFY(!visible());
  }

  void editorInspectorSynchronizesVisualAndPreciseControls() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    QVERIFY(window && document);
    window->resize(window->minimumSize());

    const auto item = [&](const QString& name) {
      if (auto* named = window->findChild<QQuickItem*>(name)) {
        return named;
      }
      const auto parents = window->findChildren<QQuickItem*>();
      for (auto* parent : parents) {
        const auto children = parent->childItems();
        for (auto* child : children) {
          if (child->objectName() == name) {
            return child;
          }
        }
      }
      return static_cast<QQuickItem*>(nullptr);
    };
    const auto center = [](QQuickItem* control) {
      return control->mapToScene({control->width() / 2, control->height() / 2}).toPoint();
    };
    const auto click = [&](QQuickItem* control) { QTest::mouseClick(window, Qt::LeftButton, {}, center(control)); };
    const auto enter = [&](QQuickItem* spin, const QByteArray& digits) {
      auto* input = spin->property("contentItem").value<QQuickItem*>();
      QVERIFY(input);
      input->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
      for (const auto digit : digits) {
        QTest::keyClick(window, digit);
      }
      QTest::keyClick(window, Qt::Key_Return);
    };
    const auto property = [&](const char* name) { return document->properties().value(name); };

    const auto before = [&](QQuickItem* upper, QQuickItem* lower) { return center(upper).y() < center(lower).y(); };
    const auto checkSwatches = [&](const QString& key, int count) {
      auto* row = item("editor-swatches-" + key);
      QVERIFY(row && row->isVisible());
      int visible = 0;
      const auto swatches = row->childItems();
      for (auto* swatch : swatches) {
        if (!swatch->objectName().startsWith("editor-")) {
          continue;
        }
        QVERIFY(swatch->isVisible());
        QVERIFY(swatch->width() >= 32);
        QVERIFY(swatch->x() >= 0);
        QVERIFY(swatch->x() + swatch->width() <= row->width() + 0.5);
        ++visible;
      }
      QCOMPARE(visible, count);
      auto* sidebar = item("editor-tool-settings");
      QVERIFY(sidebar);
      const auto left = row->mapToItem(sidebar, QPointF{}).x();
      QVERIFY(qAbs(left - (sidebar->width() - left - row->width())) < 0.5);
    };

    document->setTool(EditorDocument::Ellipse);
    QVERIFY(!window->grabWindow().isNull());
    auto* width = item("editor-stroke-width");
    auto* five = item("editor-stroke-preset-5");
    auto* eight = item("editor-stroke-preset-8");
    QVERIFY(width && five && eight);
    auto* fill = item("editor-swatch-fill");
    auto* color = item("editor-swatch-color");
    auto* fills = item("editor-swatches-fill");
    auto* strokes = item("editor-swatches-color");
    QVERIFY(fill && color && fills && strokes);
    QVERIFY(before(fill, fills));
    QVERIFY(before(fills, color));
    QVERIFY(before(color, strokes));
    QVERIFY(before(strokes, width));
    QVERIFY(before(width, five));
    checkSwatches("fill", 7);
    checkSwatches("color", 6);
    click(five);
    QCOMPARE(property("width").toInt(), 5);
    QCOMPARE(width->property("value").toInt(), 5);
    QVERIFY(five->property("checked").toBool());
    checkSelectedSurface(five);
    click(five);
    QVERIFY(five->property("checked").toBool());
    enter(width, "7");
    QCOMPARE(property("width").toInt(), 7);
    QVERIFY(!five->property("checked").toBool());
    QVERIFY(!eight->property("checked").toBool());
    enter(width, "8");
    QVERIFY(eight->property("checked").toBool());
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(property("width").toInt(), 9);
    auto* up = QQmlProperty::read(width, "up.indicator").value<QQuickItem*>();
    auto* down = QQmlProperty::read(width, "down.indicator").value<QQuickItem*>();
    QVERIFY(up && down);
    click(up);
    QCOMPARE(property("width").toInt(), 10);
    click(down);
    QCOMPARE(property("width").toInt(), 9);
    enter(width, "256");
    QVERIFY(!up->isEnabled() && down->isEnabled());
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(property("width").toInt(), 256);
    enter(width, "1");
    QVERIFY(up->isEnabled() && !down->isEnabled());
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(property("width").toInt(), 1);
    QVERIFY(!eight->property("checked").toBool());

    document->setTool(EditorDocument::Number);
    QVERIFY(!window->grabWindow().isNull());
    auto* slider = item("editor-badge-size-slider");
    auto* size = item("editor-badge-size");
    auto* circle = item("editor-badge-shape-0");
    auto* square = item("editor-badge-shape-1");
    QVERIFY(slider && size && circle && square);
    auto* typography = item("editor-font-button");
    QVERIFY(typography);
    QVERIFY(before(color, strokes));
    QVERIFY(before(strokes, circle));
    QVERIFY(before(circle, size));
    QVERIFY(before(size, slider));
    QVERIFY(before(slider, typography));
    checkSwatches("color", 6);
    click(square);
    QVERIFY(property("square").toBool());
    QVERIFY(square->property("checked").toBool());
    checkSelectedSurface(square);
    QVERIFY(!circle->property("checked").toBool());
    click(circle);
    QVERIFY(!property("square").toBool());
    enter(size, "41");
    QCOMPARE(slider->property("value").toInt(), 41);

    QSignalSpy edits(document, &EditorDocument::toolDefaultChanged);
    const auto start = center(slider);
    QTest::mousePress(window, Qt::LeftButton, {}, start);
    QTest::mouseMove(window, start + QPoint(20, 0));
    QTest::mouseMove(window, start + QPoint(40, 0));
    QCOMPARE(edits.count(), 0);
    QCOMPARE(property("size").toInt(), 41);
    QTest::mouseRelease(window, Qt::LeftButton, {}, start + QPoint(40, 0));
    QCOMPARE(edits.count(), 1);
    const int dragged = property("size").toInt();
    QVERIFY(dragged > 41);
    QCOMPARE(size->property("value").toInt(), dragged);
    slider->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Left);
    QCOMPARE(edits.count(), 2);
    QCOMPARE(property("size").toInt(), dragged - 1);
    QCOMPARE(size->property("value").toInt(), dragged - 1);

    const auto checkSpin = [&](QQuickItem* spin, const QString& name) {
      QVERIFY(spin && spin->isVisible());
      QCOMPARE(accessibleName(spin), name + " in source pixels");
      enter(spin, "256");
      QCOMPARE(spin->property("value").toInt(), 256);
      QVERIFY(!window->grabWindow().isNull());
      checkPixelInput(spin->property("contentItem").value<QQuickItem*>());
    };
    QCOMPARE(accessibleName(slider), QString("Badge size in source pixels"));
    checkSpin(size, "Badge size");
    document->setTool(EditorDocument::Rectangle);
    QCOMPARE(accessibleName(five), QString("Stroke width: 5 source pixels"));
    checkSpin(width, "Stroke width");
    checkSpin(item("editor-corner-radius"), "Corner radius");
    document->setTool(EditorDocument::Blur);
    checkSpin(item("editor-blur-strength"), "Blur strength");

    document->setTool(EditorDocument::AnnotationBox);
    QVERIFY(!window->grabWindow().isNull());
    auto* title = item("editor-tool-title");
    QVERIFY(title);
    QCOMPARE(title->property("text").toString(), QString("Annotation Box"));
    QCOMPARE(title->property("lineCount").toInt(), 1);
  }

  void editorFontDialogDraftsAndRestoresFocus_data() {
    QTest::addColumn<int>("tool");
    QTest::newRow("text") << int(EditorDocument::Text);
    QTest::newRow("annotation box") << int(EditorDocument::AnnotationBox);
    QTest::newRow("number") << int(EditorDocument::Number);
  }

  void editorFontDialogDraftsAndRestoresFocus() {
    QFETCH(int, tool);
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QVERIFY(document);
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    window->resize(window->minimumSize());
    auto* button = window->findChild<QQuickItem*>("editor-font-button");
    auto* dialog = window->findChild<QObject*>("editor-font-dialog");
    QVERIFY(button && dialog);
    QVERIFY(!button->isVisible());

    const bool badge = tool == EditorDocument::Number;
    const QString unavailable("Unavailable font picker test family");
    document->setTool(tool);
    document->setPropertyValue("size", 31);
    document->setFontProperties(unavailable, 650, true, 31);
    const auto original = document->properties();
    QVERIFY(button->isVisible());
    auto* search = dialog->findChild<QQuickItem*>("editor-font-search");
    auto* families = dialog->findChild<QQuickItem*>("editor-font-families");
    auto* size = dialog->findChild<QQuickItem*>("editor-font-size");
    auto* sample = dialog->findChild<QQuickItem*>("editor-font-sample");
    auto* weight = dialog->findChild<QQuickItem*>("editor-font-weight");
    auto* italic = dialog->findChild<QQuickItem*>("editor-font-italic");
    auto* cancel = dialog->findChild<QQuickItem*>("editor-font-cancel");
    auto* ok = dialog->findChild<QQuickItem*>("editor-font-ok");
    QVERIFY(search && families && size && sample && weight && italic && cancel && ok);
    const auto visible = [&] { return dialog->property("visible").toBool(); };
    const auto openPicker = [&] {
      button->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_Space);
      QTRY_VERIFY(visible());
      QTRY_VERIFY(search->hasActiveFocus());
    };
    const auto click = [&](QQuickItem* item) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };

    openPicker();
    QTRY_COMPARE(window->size(), QSize(760, 520));
    auto* preview = dialog->findChild<QQuickItem*>("editor-font-preview");
    auto* controls = dialog->findChild<QQuickItem*>("editor-font-controls");
    QVERIFY(preview && controls);
    QCOMPARE(accessibleName(preview), QString("Font preview"));
    QTest::keyClick(window, Qt::Key_Return);
    QVERIFY(search->hasActiveFocus());
    QCOMPARE(size->isVisible(), !badge);
    QCOMPARE(size->property("text").toString(), QString("31"));
    QCOMPARE(weight->property("currentValue").toInt(), 650);
    const auto previewFont = [&] { return sample->property("font").value<QFont>(); };
    QCOMPARE(previewFont().family(), unavailable);
    QCOMPARE(previewFont().pixelSize(), badge ? 15 : 31);
    QCOMPARE(previewFont().italic(), true);
    QCOMPARE(sample->property("text").toString(), badge ? QString("123") : QString("Aa Bb Cc 123"));
    QVERIFY(families->property("currentIndex").toInt() >= 0);
    search->setProperty("text", "nonexistent test font search");
    QCOMPARE(families->property("count").toInt(), 0);
    search->setProperty("text", unavailable);
    QCOMPARE(families->property("count").toInt(), 1);
    QTest::keyClick(window, Qt::Key_Tab);
    QTRY_VERIFY(families->hasActiveFocus());
    auto* ring = families->parentItem()->findChild<QQuickItem*>("interaction-focus", Qt::FindDirectChildrenOnly);
    QVERIFY(ring && ring->isVisible());
    const auto originalPalette = QGuiApplication::palette();
    const auto restorePalette = qScopeGuard([&] { QGuiApplication::setPalette(originalPalette); });
    auto changed = originalPalette;
    changed.setColor(QPalette::Accent, QColor(0xffdd42));
    auto* scroll = controls->property("contentItem").value<QQuickItem*>();
    QVERIFY(scroll);
    const auto scrollOffset = scroll->property("contentY");
    QGuiApplication::setPalette(changed);
    QCoreApplication::processEvents();
    QVERIFY(visible() && families->hasActiveFocus() && ring->isVisible());
    QCOMPARE(scroll->property("contentY"), scrollOffset);
    QCOMPARE(dialog->property("draftFamily").toString(), unavailable);
    QCOMPARE(search->property("text").toString(), unavailable);
    QGuiApplication::setPalette(originalPalette);
    QTest::keyClick(window, Qt::Key_Enter);
    QVERIFY(families->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab);
    QVERIFY(weight->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(dialog->property("comboOpen").toBool());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!dialog->property("comboOpen").toBool());
    QVERIFY(visible());

    if (!badge) {
      QCOMPARE(accessibleName(size), QString("Font size in source pixels"));
      QVERIFY(accessibleName(button).contains("31 source pixels"));
      QTest::keyClick(window, Qt::Key_Tab);
      QVERIFY(size->hasActiveFocus());
      const auto setSize = [&](const QByteArray& digits) {
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        for (auto digit : digits) QTest::keyClick(window, digit);
      };
      setSize("8");
      QTRY_VERIFY(!preview->activeFocusOnTab());
      setSize("256");
      QCOMPARE(previewFont().pixelSize(), 256);
      QTRY_VERIFY(preview->activeFocusOnTab());
      QVERIFY(!window->grabWindow().isNull());
      checkPixelInput(size);
      QTest::keyClick(window, Qt::Key_Tab);
      QVERIFY(italic->hasActiveFocus());
      QTest::keyClick(window, Qt::Key_Tab);
      QVERIFY(preview->hasActiveFocus());
      auto* previewRing =
          preview->parentItem()->findChild<QQuickItem*>("interaction-focus", Qt::FindDirectChildrenOnly);
      QVERIFY(previewRing && previewRing->isVisible());
      QVERIFY(controls->boundingRect().contains(previewRing->mapRectToItem(controls, previewRing->boundingRect())));
      QVERIFY(controls->boundingRect().contains(preview->mapRectToItem(controls, preview->boundingRect())));
      const auto offset = [&] {
        return QPointF(preview->property("contentX").toReal(), preview->property("contentY").toReal());
      };
      QTest::keyClick(window, Qt::Key_Right);
      QTest::keyClick(window, Qt::Key_Down);
      QCOMPARE(offset(), QPointF(40, 40));
      sendWheel(window, preview->mapToScene(preview->boundingRect().center()).toPoint(), {0, -120}, {}, Qt::NoModifier);
      QTRY_VERIFY(offset().y() > 40);
      QTest::keyClick(window, Qt::Key_End);
      const QPointF end(preview->property("contentWidth").toReal() - preview->width(),
                        preview->property("contentHeight").toReal() - preview->height());
      QCOMPARE(offset(), end);
      QTest::keyClick(window, Qt::Key_Left);
      QTest::keyClick(window, Qt::Key_Up);
      QCOMPARE(offset(), end - QPointF(40, 40));
      QTest::keyClick(window, Qt::Key_Home);
      QCOMPARE(offset(), QPointF());
      QTest::keyClick(window, Qt::Key_End);
      QTest::keyClick(window, Qt::Key_Tab);
      QVERIFY(cancel->hasActiveFocus());
      QTest::keyClick(window, Qt::Key_Tab);
      QVERIFY(ok->hasActiveFocus());
      QVERIFY(QRectF(QPointF(), window->size()).contains(ok->mapRectToScene(ok->boundingRect())));
      QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
      QTRY_VERIFY(button->hasActiveFocus());
      QCOMPARE(document->properties().value("size").toInt(), 256);
      openPicker();
      QCOMPARE(offset(), QPointF());
      preview->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_End);
      size->forceActiveFocus();
      setSize("8");
      QTRY_COMPARE(offset(), QPointF());
      setSize("31");
      QTest::keyClick(window, Qt::Key_Enter);
      QTRY_VERIFY(button->hasActiveFocus());
      openPicker();
    } else {
      QVERIFY(!preview->activeFocusOnTab());
    }

    click(italic);
    QCOMPARE(previewFont().italic(), false);
    if (!badge) {
      size->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
      QTest::keyClick(window, Qt::Key_0);
      QVERIFY(!ok->isEnabled());
      QTest::keyClick(window, Qt::Key_Return);
      QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
      QVERIFY(size->hasActiveFocus());
      QCOMPARE(size->property("text").toString(), QString("0"));
      click(ok);
      QVERIFY(visible());
    }
    cancel->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_P);
    QCOMPARE(document->tool(), tool);
    QCOMPARE(document->properties(), original);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(button->hasActiveFocus());

    openPicker();
    QCOMPARE(previewFont().italic(), true);
    click(italic);
    click(cancel);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(button->hasActiveFocus());
    QCOMPARE(document->properties(), original);

    openPicker();
    click(italic);
    if (!badge) {
      size->forceActiveFocus();
      QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
      QTest::keyClick(window, Qt::Key_8);
      QCOMPARE(previewFont().pixelSize(), 8);
    }
    click(ok);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(button->hasActiveFocus());
    QCOMPARE(document->properties().value("italic").toBool(), false);
    QCOMPARE(document->properties().value("weight").toInt(), 650);
    QCOMPARE(document->properties().value("family").toString(), unavailable);
    QCOMPARE(document->properties().value("size").toInt(), badge ? 31 : 8);

    QImage fixture(320, 240, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    document->setTool(tool);
    const auto defaults = document->properties();
    const QPointF origin(40, 150);
    const QPointF end(150, 65);
    document->begin(origin, 1);
    document->finish(end);
    if (document->editingText()) {
      document->commitText("Sample label");
    }
    document->setTool(EditorDocument::Select);
    const auto hit = tool == EditorDocument::AnnotationBox ? end : origin;
    document->begin(hit, 1);
    document->finish(hit);
    QCOMPARE(document->propertyTool(), tool);
    document->setFontProperties(unavailable, 650, true, 31);
    const auto marked = document->render();

    openPicker();
    QCOMPARE(weight->property("currentValue").toInt(), 650);
    QCOMPARE(previewFont().family(), unavailable);
    QCOMPARE(previewFont().pixelSize(), badge ? defaults.value("size").toInt() / 2 : 31);
    cancel->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_U, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_Delete);
    QCOMPARE(document->render(), marked);
    weight->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(weight->property("currentValue").toInt(), int(QFont::Bold));
    click(italic);
    QCOMPARE(document->render(), marked);
    QTest::keyClick(window, Qt::Key_Enter, Qt::ControlModifier);
    QTRY_VERIFY(!visible());
    QCOMPARE(document->properties().value("weight").toInt(), int(QFont::Bold));
    QCOMPARE(document->properties().value("italic").toBool(), false);
    QVERIFY(document->render() != marked);
    document->undo();
    QCOMPARE(document->render(), marked);
    document->setTool(tool);
    QCOMPARE(document->properties(), defaults);
  }

  void editorToolZoomAndHistoryShortcuts() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QVERIFY(document);
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    auto* zoomIn = window->findChild<QQuickItem*>("editor-zoom-in");
    auto* zoomOut = window->findChild<QQuickItem*>("editor-zoom-out");
    QVERIFY(zoom && zoomIn && zoomOut);

    const auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
      QTest::keyClick(window, code, modifiers);
    };
    const auto index = [&] { return zoom->property("currentIndex").toInt(); };
    const auto click = [&](QQuickItem* item) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    const std::pair<Qt::Key, EditorDocument::Tool> bindings[] = {
        {Qt::Key_P, EditorDocument::Pen},     {Qt::Key_R, EditorDocument::Rectangle},
        {Qt::Key_E, EditorDocument::Ellipse}, {Qt::Key_A, EditorDocument::Arrow},
        {Qt::Key_T, EditorDocument::Text},    {Qt::Key_X, EditorDocument::AnnotationBox},
        {Qt::Key_N, EditorDocument::Number},  {Qt::Key_B, EditorDocument::Blur},
        {Qt::Key_S, EditorDocument::Select},
    };
    for (const auto& [shortcut, tool] : bindings) {
      key(shortcut);
      QCOMPARE(document->tool(), tool);
    }

    // Fit must fall below the largest explicit zoom level.
    QImage fixture(2400, 1600, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);

    document->setTool(EditorDocument::Rectangle);
    document->begin({20, 20}, 6);
    document->finish({50, 50});
    const auto marked = document->render();
    QVERIFY(document->canUndo());
    key(Qt::Key_U, Qt::ControlModifier);
    const auto unmarked = document->render();
    QVERIFY(marked != unmarked);
    document->setTool(EditorDocument::Select);
    key(Qt::Key_R);
    QCOMPARE(document->tool(), EditorDocument::Rectangle);
    QCOMPARE(document->render(), unmarked);
    key(Qt::Key_R, Qt::ControlModifier);
    QCOMPARE(document->render(), marked);
    QTest::keySequence(window, QKeySequence(QKeySequence::Undo));
    QCOMPARE(document->render(), unmarked);
    QTest::keySequence(window, QKeySequence(QKeySequence::Redo));
    QCOMPARE(document->render(), marked);

    auto* width = window->findChild<QQuickItem*>("editor-stroke-width");
    QVERIFY(width);
    auto* input = width->property("contentItem").value<QQuickItem*>();
    QVERIFY(input);
    input->forceActiveFocus();
    QVERIFY(input->hasActiveFocus());
    key(Qt::Key_P);
    key(Qt::Key_U, Qt::ControlModifier);
    QCOMPARE(document->tool(), EditorDocument::Rectangle);
    QCOMPARE(document->render(), marked);
    QVERIFY(document->canUndo() && !document->canRedo());
    zoom->forceActiveFocus();
    key(Qt::Key_U, Qt::ControlModifier);
    input->forceActiveFocus();
    key(Qt::Key_R, Qt::ControlModifier);
    QCOMPARE(document->render(), unmarked);
    QVERIFY(document->canRedo());

    zoom->forceActiveFocus();
    QCOMPARE(index(), 0);
    QVERIFY(zoomIn->isEnabled());
    click(zoomIn);
    const auto firstStep = index();
    key(Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(index(), 0);
    key(Qt::Key_Plus, Qt::ControlModifier);
    QCOMPARE(index(), firstStep);
    QVERIFY(zoomIn->isEnabled());
    click(zoomIn);
    const auto secondStep = index();
    key(Qt::Key_Minus, Qt::ControlModifier);
    QCOMPARE(index(), firstStep);
    key(Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(index(), secondStep);

    const auto count = zoom->property("count").toInt();
    for (int i = 0; i < count; ++i) key(Qt::Key_Plus, Qt::ControlModifier);
    QCOMPARE(index(), count - 1);
    QVERIFY(!zoomIn->isEnabled());
    for (int i = 0; i < count; ++i) key(Qt::Key_Minus, Qt::ControlModifier);
    QCOMPARE(index(), 1);
    QVERIFY(!zoomOut->isEnabled());

    input->forceActiveFocus();
    QVERIFY(input->hasActiveFocus());
    key(Qt::Key_Plus, Qt::ControlModifier);
    key(Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(index(), 1);

    zoom->forceActiveFocus();
    key(Qt::Key_C);
    QVERIFY(document->cropping());
    key(Qt::Key_P);
    key(Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(document->tool(), EditorDocument::Rectangle);
    QVERIFY(document->cropping());
    QCOMPARE(index(), 1);
    key(Qt::Key_Escape);
    QVERIFY(!document->cropping());

    auto* popup = zoom->property("popup").value<QObject*>();
    QVERIFY(popup);
    QVERIFY(QMetaObject::invokeMethod(popup, "open"));
    QVERIFY(popup->property("visible").toBool());
    key(Qt::Key_P);
    key(Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(document->tool(), EditorDocument::Rectangle);
    QCOMPARE(index(), 1);
    QVERIFY(QMetaObject::invokeMethod(popup, "close"));
    QTRY_VERIFY(!popup->property("visible").toBool());
    key(Qt::Key_0, Qt::ControlModifier);
    QCOMPARE(index(), 0);
  }

  void editorKeyboardHelp() {
    QTest::failOnWarning(QRegularExpression("qrc:/screenshot/Editor.qml:"));
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(writeConfig("[general]\nclose_after_copy = false\nclose_after_save = false"));
    const auto destination = helpers.filePath("help-save.png");
    const auto copied = helpers.filePath("help-copy.png");
    QVERIFY(writeHelper(QDir(helpers.path()), "wl-copy", "/usr/bin/cat > '" + copied.toUtf8() + "'"));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.path = destination, .target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    auto* document = qobject_cast<EditorDocument*>(workflow.document());
    QVERIFY(document);
    // Fit must be below the largest explicit zoom level.
    QImage fixture(2400, 1600, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    auto* guides = window->findChild<QQuickItem*>("editor-show-guides");
    auto* help = window->findChild<QQuickItem*>("editor-keyboard-help-button");
    auto* dialog = window->findChild<QObject*>("editor-keyboard-help");
    auto* width = window->findChild<QQuickItem*>("editor-stroke-width");
    QVERIFY(zoom && guides && help && dialog && width);
    auto* input = width->property("contentItem").value<QQuickItem*>();
    auto* popup = zoom->property("popup").value<QObject*>();
    QVERIFY(input && popup);
    const auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
      QTest::keyClick(window, code, modifiers);
    };
    const auto click = [&](QQuickItem* item) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
    };
    const auto visible = [&] { return dialog->property("visible").toBool(); };
    const auto zoomIndex = [&] { return zoom->property("currentIndex").toInt(); };

    window->resize(window->minimumSize());
    QTRY_COMPARE(window->size(), QSize(760, 520));
    QTRY_VERIFY(help->mapToScene({0, 0}).x() >= guides->mapToScene({guides->width(), 0}).x());
    QTRY_VERIFY(help->mapToScene({help->width(), help->height()}).y() <= window->height());
    zoom->forceActiveFocus();
    QVERIFY(zoom->hasActiveFocus());
    click(help);
    QTRY_VERIFY(dialog->property("opened").toBool());
    QVERIFY(dialog->property("modal").toBool());
    QVERIFY(dialog->property("height").toReal() < window->height());
    auto* scroll = dialog->findChild<QQuickItem*>("editor-keyboard-help-scroll");
    QVERIFY(scroll);
    QVERIFY(scroll->property("contentHeight").toReal() > scroll->height());
    QStringList labels;
    const auto collect = [&](auto&& self, QQuickItem* item) -> void {
      labels.append(item->property("text").toString());
      for (auto* child : item->childItems()) self(self, child);
    };
    collect(collect, scroll);
    for (auto label : {"Zoom at pointer", "Ctrl+Wheel", "Pan with any tool", "Middle-button drag", "Space + left drag",
                       "Apply color or font size field", "Apply color or font draft"})
      QVERIFY(labels.contains(label));
    auto* list = scroll->property("contentItem").value<QQuickItem*>();
    QVERIFY(list);
    sendWheel(window, scroll->mapToScene(scroll->boundingRect().center()).toPoint(), {0, -120}, {}, Qt::NoModifier);
    QTRY_VERIFY(list->property("contentY").toReal() > 0);
    auto* close = dialog->findChild<QQuickItem*>("editor-keyboard-help-close");
    QVERIFY(close);
    click(close);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(zoom->hasActiveFocus());

    key(Qt::Key_Question);
    QTRY_VERIFY(visible());
    key(Qt::Key_P);
    key(Qt::Key_Plus, Qt::ControlModifier);
    QTest::keySequence(window, QKeySequence(QKeySequence::Copy));
    QTest::keySequence(window, QKeySequence(QKeySequence::Save));
    QCOMPARE(document->tool(), EditorDocument::Select);
    QCOMPARE(zoomIndex(), 0);
    QVERIFY(!QFileInfo::exists(destination));
    QVERIFY(!QFileInfo::exists(copied));

    key(Qt::Key_Escape);
    QTRY_VERIFY(!visible());
    QTRY_VERIFY(zoom->hasActiveFocus());
    key(Qt::Key_P);
    QCOMPARE(document->tool(), EditorDocument::Pen);
    key(Qt::Key_Plus, Qt::ControlModifier);
    QVERIFY(zoomIndex() > 0);

    key(Qt::Key_Question, Qt::ShiftModifier);
    QTRY_VERIFY(visible());
    key(Qt::Key_Escape);
    QTRY_VERIFY(!visible());

    input->forceActiveFocus();
    QVERIFY(input->hasActiveFocus());
    QVERIFY(!help->isEnabled());
    key(Qt::Key_Question);
    QVERIFY(!visible());

    zoom->forceActiveFocus();
    key(Qt::Key_C);
    QVERIFY(document->cropping());
    QVERIFY(!help->isEnabled());
    key(Qt::Key_Question);
    QVERIFY(!visible());
    key(Qt::Key_Escape);
    QVERIFY(!document->cropping());

    QVERIFY(QMetaObject::invokeMethod(popup, "open"));
    QVERIFY(popup->property("visible").toBool());
    QVERIFY(!help->isEnabled());
    key(Qt::Key_Question, Qt::ShiftModifier);
    QVERIFY(!visible());
    QVERIFY(QMetaObject::invokeMethod(popup, "close"));
    QTRY_VERIFY(!popup->property("visible").toBool());

    QTest::keySequence(window, QKeySequence(QKeySequence::Copy));
    QTRY_VERIFY(!workflow.exporting());
    QTRY_VERIFY(QFileInfo::exists(copied));
    QTest::keySequence(window, QKeySequence(QKeySequence::Save));
    QTRY_VERIFY(!workflow.exporting());
    QTRY_VERIFY(QFileInfo::exists(destination));
  }

  void editorSavesOnlyOnRequest() {
    const auto themePaths = QIcon::themeSearchPaths();
    const auto fallbackPaths = QIcon::fallbackSearchPaths();
    const QScopeGuard restoreThemePaths([&] {
      QIcon::setThemeSearchPaths(themePaths);
      QIcon::setFallbackSearchPaths(fallbackPaths);
    });
    QIcon::setThemeSearchPaths({});
    QIcon::setFallbackSearchPaths({});

    QTest::failOnWarning(QRegularExpression("Both point size and pixel size set"));
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(writeConfig("[general]\nclose_after_copy = false\nclose_after_save = false"));
    const auto destination = helpers.filePath("editor.png");
    const auto copied = helpers.filePath("clipboard.png");
    QVERIFY(writeHelper(QDir(helpers.path()), "wl-copy", "/usr/bin/cat > '" + copied.toUtf8() + "'"));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.path = destination, .target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    QVERIFY(workflow.fixedSavePath());
    QVERIFY(!QFileInfo::exists(destination));
    auto* document = qobject_cast<screenshot::EditorDocument*>(workflow.document());
    QVERIFY(document);
    QImage fixture(160, 100, QImage::Format_RGB32);
    fixture.setColorSpace(QColorSpace::DisplayP3);
    fixture.fill(Qt::black);
    document->reset(fixture);

    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    auto* copyButton = window->findChild<QQuickItem*>("editor-copy");
    auto* saveButton = window->findChild<QQuickItem*>("editor-save");
    QVERIFY(canvas && zoom && copyButton && saveButton);

    document->setTool(EditorDocument::Rectangle);
    QHash<QString, QQuickItem*> railButtons;
    QSet<QUrl> loadedIcons;
    QList<QQuickItem*> items{window->contentItem()};
    while (!items.isEmpty()) {
      auto* item = items.takeLast();
      items.append(item->childItems());
      const QString prefix = "editor-rail-";
      if (item->objectName().startsWith(prefix)) {
        railButtons.insert(item->objectName().sliced(prefix.size()), item);
      }
      const auto source = item->property("source").toUrl();
      if (source.scheme() == "qrc" && source.path().startsWith("/screenshot/icons/")) {
        QTRY_COMPARE(item->property("status").toString(), QString("Ready"));
        QVERIFY(item->isVisible());
        loadedIcons.insert(source);
      }
    }
    const QStringList icons{
        "select",         "pen",    "rectangle", "ellipse", "arrow", "line",          "text",
        "annotation-box", "number", "blur",      "crop",    "minus", "plus",          "window-close",
        "undo",           "redo",   "zoom",      "copy",    "save",  "keyboard-help", "sidebar-right"};
    QCOMPARE(loadedIcons.size(), icons.size());
    for (const auto& name : icons) {
      QVERIFY2(loadedIcons.contains(QUrl("qrc:/screenshot/icons/" + name + ".svg")), qPrintable(name));
    }

    document->setTool(EditorDocument::Select);

    const auto click = [&](QQuickItem* button) {
      QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        button->mapToScene({button->width() / 2, button->height() / 2}).toPoint());
    };
    auto* zoomIn = window->findChild<QQuickItem*>("editor-zoom-in");
    auto* zoomOut = window->findChild<QQuickItem*>("editor-zoom-out");
    auto* viewport = window->findChild<QQuickItem*>("editor-viewport");
    QVERIFY(zoomIn && zoomOut && viewport);
    QTRY_VERIFY(viewport->width() > 4 && viewport->height() > 4);
    const auto fitImage = [&](int width) {
      QImage image(width, 1, QImage::Format_RGB32);
      image.fill(Qt::black);
      document->reset(image);
      QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 0)));
    };

    fitImage(1);
    QTRY_VERIFY(canvas->width() > 4);
    QVERIFY(!zoomIn->isEnabled() && zoomOut->isEnabled());
    click(zoomIn);
    QCOMPARE(zoom->property("currentIndex").toInt(), 0);
    click(zoomOut);
    QCOMPARE(canvas->width(), 4);
    QVERIFY(!zoomIn->isEnabled());

    fitImage(qCeil(viewport->width()) * 9);
    QTRY_VERIFY(canvas->width() / document->crop().width() < 0.125);
    QVERIFY(zoomIn->isEnabled() && !zoomOut->isEnabled());
    click(zoomOut);
    QCOMPARE(zoom->property("currentIndex").toInt(), 0);
    click(zoomIn);
    QCOMPARE(canvas->width() / document->crop().width(), 0.125);
    QVERIFY(!zoomOut->isEnabled());

    const int exactWidth = qRound(viewport->width()) * 2;
    fitImage(exactWidth);
    QTRY_COMPARE(canvas->width() / exactWidth, 0.5);
    QVERIFY(zoomIn->isEnabled() && zoomOut->isEnabled());
    zoom->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Tab);
    QVERIFY(zoomOut->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab);
    QVERIFY(zoomIn->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QCOMPARE(canvas->width() / exactWidth, 0.75);
    fitImage(exactWidth);
    click(zoomOut);
    QCOMPARE(canvas->width() / exactWidth, 0.25);

    document->reset(fixture);
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 0)));

    using Document = screenshot::EditorDocument;
    const QList<std::pair<QString, Document::Tool>> tools{{"select", Document::Select},
                                                          {"rectangle", Document::Rectangle},
                                                          {"ellipse", Document::Ellipse},
                                                          {"arrow", Document::Arrow},
                                                          {"line", Document::Line},
                                                          {"text", Document::Text},
                                                          {"annotation-box", Document::AnnotationBox},
                                                          {"number", Document::Number},
                                                          {"blur", Document::Blur},
                                                          {"pen", Document::Pen}};
    auto* rail = window->findChild<QQuickItem*>("editor-tool-rail");
    auto* crop = railButtons.value("crop");
    auto* undo = railButtons.value("undo");
    auto* redo = railButtons.value("redo");
    QVERIFY(rail && crop && undo && redo);
    const auto railTooltip = [](QQuickItem* button) {
      auto* tooltip = button->findChild<QObject*>("editor-rail-tooltip");
      return tooltip ? tooltip->property("text").toString() : QString();
    };
    QCOMPARE(railTooltip(railButtons.value("annotation-box")),
             QString("Annotation Box (X)\nClick the target or drag from it to place the label."));
    QCOMPARE(accessibleName(railButtons.value("blur")), QString("Obscure"));
    const auto hint = [](QQuickItem* control, const QString& property) {
      return QQmlProperty::read(control, "ToolTip." + property, qmlContext(control));
    };
    const auto checkHint = [&](QQuickItem* control, const QString& expected) {
      QVERIFY(control);
      QCOMPARE(hint(control, "text").toString(), expected);
      QCOMPARE(hint(control, "delay").toInt(), 500);
    };
    checkHint(zoom, "Zoom level — Fit (Ctrl+0)");
    checkHint(zoomOut, "Zoom out (Ctrl+−)");
    checkHint(zoomIn, "Zoom in (Ctrl++)");
    auto* help = window->findChild<QQuickItem*>("editor-keyboard-help-button");
    QVERIFY(help);
    checkHint(help, "Keyboard shortcuts (?)");
    checkHint(window->findChild<QQuickItem*>("editor-close"), "Close editor");
    help->forceActiveFocus(Qt::TabFocusReason);
    QTRY_VERIFY(hint(help, "visible").toBool());
    QCOMPARE(railTooltip(railButtons.value("blur")), QString("Obscure (B)"));
    QCOMPARE(railTooltip(crop), QString("Crop (C)"));
    QVERIFY(railTooltip(undo).contains("Ctrl+U"));
    QVERIFY(railTooltip(redo).contains("Ctrl+R"));

    const auto originalSize = window->size();
    window->resize(1080, 700);
    QTRY_COMPARE(crop->height(), 44);
    window->resize(window->minimumSize());
    QTRY_COMPARE(window->size(), QSize(760, 520));
    QCOMPARE(zoomOut->width(), 44);
    QCOMPARE(zoomIn->width(), 44);
    QCOMPARE(zoomOut->height(), zoom->height());
    QCOMPARE(zoomIn->height(), zoom->height());
    QCOMPARE(zoomOut->mapToScene({zoomOut->width(), 0}), zoomIn->mapToScene({0, 0}));
    QList<QQuickItem*> buttons;
    for (const auto& [name, tool] : tools) {
      auto* button = railButtons.value(name);
      QVERIFY2(button, qPrintable(name));
      buttons.append(button);
      click(button);
      QCOMPARE(document->tool(), tool);
      QVERIFY(button->property("selected").toBool());
      checkSelectedSurface(button);
      if (tool == Document::Line) {
        auto* strokeWidth = window->findChild<QQuickItem*>("editor-stroke-width");
        QVERIFY(strokeWidth && strokeWidth->isVisible());
        auto* tooltip = button->findChild<QObject*>("editor-rail-tooltip");
        QVERIFY(tooltip);
        QCOMPARE(tooltip->property("delay").toInt(), 500);
        QTest::mouseMove(window, QRect(QPoint(), window->size()).center());
        QTRY_VERIFY(!button->property("hovered").toBool());
        zoom->forceActiveFocus();
        button->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(button->property("visualFocus").toBool());
        QTRY_VERIFY(tooltip->property("opened").toBool());
        zoom->forceActiveFocus();
        QTRY_VERIFY(!tooltip->property("opened").toBool());
        const auto point = button->mapToScene(button->boundingRect().center()).toPoint();
        QEnterEvent enter(point, point, window->mapToGlobal(point));
        QCoreApplication::sendEvent(window, &enter);
        QTest::mouseMove(window, point + QPoint(1, 0));
        QTRY_VERIFY(tooltip->property("opened").toBool());
        QCOMPARE(tooltip->property("text").toString(), QString("Line (Shift+L)"));
        QVERIFY(tooltip->property("x").toReal() > button->width());
        QCOMPARE(tooltip->property("y").toReal() + tooltip->property("height").toReal() / 2, button->height() / 2);
      }
      click(button);
      QVERIFY(button->property("selected").toBool());
    }
    buttons.append({crop, undo, redo});
    qreal previousBottom = 0;
    for (auto* button : buttons) {
      QVERIFY(button->isVisible());
      const auto top = button->mapToItem(rail, {0, 0});
      QVERIFY(top.y() >= previousBottom);
      QCOMPARE(top.x(), 8);
      QCOMPARE(button->width(), 44);
      QVERIFY(button->height() >= 24);
      previousBottom = top.y() + button->height();
      QVERIFY(previousBottom <= rail->height());
    }

    auto* pen = railButtons.value("pen");
    QVERIFY(!undo->isEnabled() && !redo->isEnabled());
    auto* footer = window->findChild<QQuickItem*>("editor-footer");
    auto* applyCrop = footer ? footer->findChild<QQuickItem*>("editor-crop-apply") : nullptr;
    QVERIFY(footer && applyCrop);
    // Basic gives buttons and checkboxes the same minimum height at the default font size.
    auto actionFont = applyCrop->property("font").value<QFont>();
    actionFont.setPointSize(24);
    QVERIFY(applyCrop->setProperty("font", actionFont));

    // Render synchronously so layout settles even when the offscreen window skips a swap.
    QVERIFY(!window->grabWindow().isNull());
    const auto footerHeight = footer->height();
    const auto viewportHeight = viewport->height();

    click(crop);
    QVERIFY(document->cropping());
    QVERIFY(crop->property("selected").toBool());
    // Cropping itself makes the document busy. The rail keeps its choice while disabled.
    QVERIFY(!crop->isEnabled());
    auto* cropSurface = crop->property("background").value<QQuickItem*>();
    QVERIFY(cropSurface && !cropSurface->property("filled").toBool());
    QCOMPARE(crop->opacity(), pen->opacity());
    QVERIFY(!pen->property("selected").toBool());
    QTRY_VERIFY(redo->mapToItem(rail, {0, redo->height()}).y() <= rail->height());
    QVERIFY(!window->grabWindow().isNull());
    QCOMPARE(footer->height(), footerHeight);
    QCOMPARE(viewport->height(), viewportHeight);
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(!document->cropping());
    QVERIFY(!crop->property("selected").toBool());
    QVERIFY(pen->property("selected").toBool());

    QVERIFY(!window->grabWindow().isNull());
    QCOMPARE(footer->height(), footerHeight);
    QCOMPARE(viewport->height(), viewportHeight);

    click(crop);
    document->begin({10, 10}, 1);
    document->finish({150, 90});
    QTest::keyClick(window, Qt::Key_Enter);
    QVERIFY(!document->cropping());
    QVERIFY(!crop->property("selected").toBool());
    QVERIFY(pen->property("selected").toBool());
    QVERIFY(!window->grabWindow().isNull());
    QCOMPARE(footer->height(), footerHeight);
    QCOMPARE(viewport->height(), viewportHeight);
    QVERIFY(undo->isEnabled() && !redo->isEnabled());
    click(undo);
    QVERIFY(!undo->isEnabled() && redo->isEnabled());
    click(redo);
    QVERIFY(undo->isEnabled() && !redo->isEnabled());
    QCOMPARE(document->crop(), QRect(10, 10, 140, 80));

    // Simulate a large footer taking progressively more of the available height.
    auto* railViewport = rail->findChild<QQuickItem*>("editor-rail-viewport");
    QVERIFY(railViewport);
    rail->setHeight(350);
    QCOMPARE(crop->height(), 24);
    QVERIFY(!railViewport->property("interactive").toBool());
    rail->setHeight(300);
    QCOMPARE(crop->height(), 24);
    QVERIFY(railViewport->property("interactive").toBool());
    undo->forceActiveFocus(Qt::TabFocusReason);
    QVERIFY(undo->mapToItem(railViewport, {0, undo->height()}).y() <= railViewport->height());
    buttons.first()->forceActiveFocus(Qt::BacktabFocusReason);
    QCOMPARE(railViewport->property("contentY").toReal(), 0);
    window->resize(originalSize);

    document->setTool(screenshot::EditorDocument::Pen);
    document->setPropertyValue("width", 5);
    const auto clickCanvas = [&](QPointF fraction) {
      const auto point = canvas->mapToScene({canvas->width() * fraction.x(), canvas->height() * fraction.y()});
      QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, point.toPoint());
      QVERIFY(!pen->isEnabled() && pen->property("selected").toBool());
      auto* surface = pen->property("background").value<QQuickItem*>();
      QVERIFY(surface && !surface->property("filled").toBool());
      workflow.save();
      QVERIFY(!QFileInfo::exists(destination));
      QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, point.toPoint());
      checkSelectedSurface(pen);
    };
    QVERIFY(canvas->width() > 140);
    clickCanvas({0.25, 0.25});
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 5)));
    QTRY_COMPARE(canvas->width(), 140);
    clickCanvas({0.75, 0.75});
    const auto rendered = document->render();
    QVERIFY(rendered.pixelColor(35, 20) != QColor(Qt::black));
    QVERIFY(rendered.pixelColor(105, 60) != QColor(Qt::black));

    auto* strokeWidth = window->findChild<QQuickItem*>("editor-stroke-width");
    QVERIFY(strokeWidth);
    auto* widthInput = strokeWidth->property("contentItem").value<QQuickItem*>();
    QVERIFY(widthInput);
    click(widthInput);
    QTRY_VERIFY(widthInput->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(document->render(), rendered);
    QVERIFY(!document->canRedo());

    zoom->forceActiveFocus();
    QTRY_VERIFY(zoom->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(document->render().pixelColor(105, 60), QColor(Qt::black));
    QVERIFY(document->canRedo());
    click(redo);
    QCOMPARE(document->render(), rendered);

    document->setTool(screenshot::EditorDocument::Text);
    auto* input = window->findChild<QQuickItem*>("annotation-text-input");
    QVERIFY(input);
    const auto start = canvas->mapToScene({10, 10}).toPoint();
    const auto end = canvas->mapToScene({125, 70}).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(window, end);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(input->property("text").toString(), QString());
    QTest::keyClick(window, Qt::Key_A);
    QTest::keyClick(window, Qt::Key_Return);
    QTest::keyClick(window, Qt::Key_B);
    QCOMPARE(input->property("text").toString(), QStringLiteral("a\nb"));
    const auto handleCenter = [&](Qt::Edges edges) {
      const auto name = QStringLiteral("annotation-text-handle-%1").arg(edges.toInt());
      QList<QQuickItem*> items{canvas};
      while (!items.isEmpty()) {
        auto* item = items.takeLast();
        if (item->objectName() == name && item->isVisible()) {
          return item->size() == QSizeF(8, 8) ? item->mapToScene({4, 4}).toPoint() : QPoint();
        }
        items.append(item->childItems());
      }
      return QPoint();
    };
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 6)));
    QTRY_COMPARE(canvas->width(), 210);
    const auto right = handleCenter(Qt::RightEdge);
    QVERIFY(!right.isNull());
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, right);
    QTest::mouseMove(window, right - QPoint(30, 0));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, right - QPoint(30, 0));
    QVERIFY(qFuzzyCompare(document->textBox().width(), 95.0));
    QVERIFY(input->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_C);
    QCOMPARE(input->property("text").toString(), QStringLiteral("a\nbc"));
    QCOMPARE(document->render(), rendered);
    workflow.save();
    QVERIFY(!QFileInfo::exists(destination));
    QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
    QTRY_VERIFY(!document->editingText());
    const auto withText = document->render();
    QVERIFY(withText != rendered);
    document->setTool(screenshot::EditorDocument::Select);
    const auto interior = canvas->mapToScene({30, 30}).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, interior);
    const auto corner = handleCenter(Qt::RightEdge | Qt::BottomEdge);
    QVERIFY(!corner.isNull());
    const auto smaller = corner - QPoint(105, 45);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, corner);
    QTest::mouseMove(window, smaller);
    QCOMPARE(document->render(), withText);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, smaller);
    QVERIFY(qFuzzyCompare(document->textBox().width(), 25.0));
    QVERIFY(qFuzzyCompare(document->textBox().height(), 30.0));
    QVERIFY(document->render() != withText);
    click(undo);
    QCOMPARE(document->render(), withText);
    click(redo);
    QVERIFY(document->render() != withText);
    const auto origin = document->crop().topLeft();
    document->setTool(Document::Rectangle);
    document->setPropertyValue("fill", QColor(Qt::red));
    document->begin(origin + QPointF(4, 4), 0);
    document->finish(origin + QPointF(24, 24));
    QVERIFY(document->render().pixelColor(19, 19) != QColor(Qt::black));
    document->setTool(Document::Blur);
    auto* mode = window->findChild<QQuickItem*>("editor-obscure-mode");
    auto* strength = window->findChild<QQuickItem*>("editor-blur-strength");
    QVERIFY(mode && strength);
    QVERIFY(strength->isVisible());
    QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, 1)));
    QVERIFY(!strength->isVisible());
    document->begin(origin + QPointF(8.4, 8.4), 0);
    document->finish(origin + QPointF(19.2, 19.2));
    const auto expected = document->render();
    click(copyButton);
    QTRY_VERIFY(!workflow.exporting());
    QVERIFY(!QFileInfo::exists(destination));
    click(saveButton);
    QTRY_VERIFY(!workflow.exporting());
    const QImage saved(destination);
    const QImage clipboard(copied);
    QCOMPARE(saved.size(), QSize(140, 80));
    QCOMPARE(clipboard, saved);
    QCOMPARE(saved.convertToFormat(expected.format()), expected);
    QCOMPARE(saved.pixelColor(19, 19), QColor(Qt::black));
    QCOMPARE(clipboard.colorSpace(), saved.colorSpace());
    QCOMPARE(saved.colorSpace(), document->render().colorSpace());
    QCOMPARE(workflow.page(), QString("editor"));
  }

  void annotationBoxAtTwoHundredPercent() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", grimScript(true)));
    QVERIFY(writeConfig("[general]\nclose_after_copy = false\nclose_after_save = false"));
    const auto destination = helpers.filePath("callout.png");
    const auto copied = helpers.filePath("callout-clipboard.png");
    QVERIFY(writeHelper(QDir(helpers.path()), "wl-copy", "/usr/bin/cat > '" + copied.toUtf8() + "'"));
    QVERIFY(registry.connectInProcess());
    Workflow workflow({.path = destination, .target = CaptureTarget::Screen, .editor = true});
    workflow.start();
    QTRY_COMPARE(workflow.page(), QString("editor"));
    using Document = screenshot::EditorDocument;
    auto* document = qobject_cast<Document*>(workflow.document());
    QVERIFY(document);
    QImage fixture(260, 240, QImage::Format_RGB32);
    fixture.fill(Qt::black);
    document->reset(fixture);
    document->startCrop();
    document->begin({20, 25}, 0);
    document->finish({240, 215});
    document->applyCrop();
    const auto unmarked = document->render();

    QTRY_VERIFY(qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow()));
    auto* window = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    auto* canvas = window->findChild<QQuickItem*>("editor-canvas");
    auto* zoom = window->findChild<QQuickItem*>("editor-zoom");
    auto* input = window->findChild<QQuickItem*>("annotation-text-input");
    QVERIFY(canvas && zoom && input);
    QVERIFY(QMetaObject::invokeMethod(zoom, "activated", Q_ARG(int, 7)));
    QTRY_COMPARE(canvas->width(), 440.0);
    const auto scene = [&](QPointF source) {
      return canvas->mapToScene((source - document->crop().topLeft()) * 2).toPoint();
    };
    const auto drag = [&](QPointF from, QPointF to) {
      QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, scene(from));
      QTest::mouseMove(window, scene(to));
      QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, scene(to));
    };

    document->setTool(Document::AnnotationBox);
    const QPointF target(90, 142);
    const QPointF label(80, 61);
    drag(target, label);
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(document->textBox().center(), label);
    const auto singleLine = document->textBox().height();
    QTest::keyClick(window, Qt::Key_A);
    QTest::keyClick(window, Qt::Key_Return, Qt::ShiftModifier);
    QTest::keyClick(window, Qt::Key_B);
    QCOMPARE(document->draftText(), QStringLiteral("a\nb"));
    QVERIFY(document->textBox().height() > singleLine);
    workflow.copy();
    workflow.save();
    QVERIFY(!QFileInfo::exists(copied));
    QVERIFY(!QFileInfo::exists(destination));
    QCOMPARE(document->render(), unmarked);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(!document->editingText());
    const auto committed = document->render();
    QVERIFY(committed != unmarked);
    QCOMPARE(document->tool(), Document::AnnotationBox);

    drag({170, 60}, {162, 162});
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(document->textBox().center(), QPointF(162, 162));
    QTest::keyClick(window, Qt::Key_C);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!document->editingText());
    QCOMPARE(document->render(), committed);

    document->setTool(Document::Select);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scene(label));
    QCOMPARE(document->selectionEndpoints(), QVariantList{target});
    QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, scene(label));
    QTRY_VERIFY(input->hasActiveFocus());
    QCOMPARE(input->property("text").toString(), QStringLiteral("a\nb"));
    QTest::keyClick(window, Qt::Key_C);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!document->editingText());
    QCOMPARE(document->render(), committed);

    workflow.copy();
    QTRY_VERIFY(!workflow.exporting());
    workflow.save();
    QTRY_VERIFY(!workflow.exporting());
    QTRY_VERIFY(QFileInfo::exists(copied));
    QTRY_VERIFY(QFileInfo::exists(destination));
    const QImage saved(destination);
    const QImage clipboard(copied);
    QCOMPARE(saved, clipboard);
    QCOMPARE(saved.convertToFormat(committed.format()), committed);
  }

  void screenOutput() {
    Registry registry;
    registry.advertise(screenProtocol);
    registry.advertise(layoutProtocol);
    QVERIFY(writeHelper(QDir(helpers.path()), "wlr-randr", layout));
    QVERIFY(writeHelper(QDir(helpers.path()), "grim",
                        QByteArray("for arg do [ \"$arg\" != -c ] || exit 1; done\n") + grimScript(true)));
    const auto state = helpers.filePath("state");
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("XDG_STATE_HOME", state);
    QSettings settings(QDir(state).filePath("holonight-screenshot/launcher.ini"), QSettings::IniFormat);
    settings.setValue("target", "window");
    settings.setValue("delayMs", 10000);
    settings.setValue("includeCursor", true);
    settings.sync();
    QCOMPARE(settings.status(), QSettings::NoError);
    const auto destination = helpers.filePath("capture.png");
    QProcess cli;
    QVERIFY(registry.startCli(cli, {"--output", destination, "--delay-ms", "0"}, environment));
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.exitCode(), 0);
    QVERIFY(!QImage(destination).isNull());

    QFile file(destination);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto original = file.readAll();
    file.close();
    QVERIFY(writeHelper(QDir(helpers.path()), "grim", "echo invalid-png"));
    QVERIFY(registry.startCli(cli, {"--target", "screen", "--output", destination}, environment));
    QTRY_COMPARE(cli.state(), QProcess::NotRunning);
    QCOMPARE(cli.exitCode(), 1);
    QVERIFY(cli.readAllStandardError().contains("invalid PNG"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
    settings.sync();
    QCOMPARE(settings.value("target").toString(), QString("window"));
    QCOMPARE(settings.value("delayMs").toInt(), 10000);
    QVERIFY(settings.value("includeCursor").toBool());
  }

 private:
  static bool writeConfig(const QByteArray& contents) {
    QFile file(configPath());
    return QDir().mkpath(QFileInfo(file).absolutePath()) && file.open(QIODevice::WriteOnly) &&
           file.write(contents) == contents.size();
  }

  QTemporaryDir helpers;
};

}  // namespace

QTEST_MAIN(SessionTest)
#include "session_test.moc"
