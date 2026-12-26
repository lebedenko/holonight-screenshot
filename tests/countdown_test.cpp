#include "countdown.h"

#include "capture_controller.h"
#include "layer-shell-server.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QSocketNotifier>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server-protocol.h>

using namespace screenshot;
using namespace std::chrono_literals;

namespace {
struct Source final : DesktopAcquisition {
  int starts = 0;
  bool canceled = false;
  void start(CursorPolicy cursor) override {
    QCOMPARE(cursor, CursorPolicy::Include);
    ++starts;
  }
  void cancel() override { canceled = true; }
};

struct Server {
  wl_display* display = wl_display_create();
  wl_event_loop* loop = wl_display_get_event_loop(display);
  QSocketNotifier events{wl_event_loop_get_fd(loop), QSocketNotifier::Read};
  wl_resource* role = nullptr;
  wl_resource* output = nullptr;
  wl_global* monitor = nullptr;
  bool reject = false;
  bool ack = false;
  bool emptyInput = false;
  bool attached = false;
  bool configured = false;
  int maps = 0;
  int unmaps = 0;
  int destroyed = 0;
  int width = 0;

  static Server& get(wl_resource* resource) { return *static_cast<Server*>(wl_resource_get_user_data(resource)); }
  static void destroy(wl_client*, wl_resource* resource) { wl_resource_destroy(resource); }

  static void createSurface(wl_client* client, wl_resource* compositor, uint32_t id) {
    auto* surface = wl_resource_create(client, &wl_surface_interface, 1, id);
    static const struct wl_surface_interface requests{
        .destroy = destroy,
        .attach =
            [](wl_client*, wl_resource* r, wl_resource* buffer, int, int) {
              auto& s = get(r);
              s.attached = buffer;
              if (buffer) {
                QVERIFY(s.ack);
                auto* shm = wl_shm_buffer_get(buffer);
                QVERIFY(shm);
                QCOMPARE(wl_shm_buffer_get_width(shm), s.width);
                QCOMPARE(wl_shm_buffer_get_height(shm), 52);
                wl_shm_buffer_begin_access(shm);
                const auto* data = static_cast<const QRgb*>(wl_shm_buffer_get_data(shm));
                const QImage image(reinterpret_cast<const uchar*>(data), s.width, 52,
                                   QImage::Format_ARGB32_Premultiplied);
                const auto badge = image.copy();
                wl_shm_buffer_end_access(shm);
                QCOMPARE(qAlpha(badge.pixel(0, 0)), 0);
                const QColor accent(0x5e, 0xa2, 0xff);
                QCOMPARE(badge.pixelColor(s.width / 2, 0), accent);
                QCOMPARE(badge.pixelColor(s.width / 2, 51), accent);
                QCOMPARE(badge.pixelColor(0, 26), accent);
                QCOMPARE(badge.pixelColor(s.width - 1, 26), accent);
                QCOMPARE(badge.pixelColor(1, 26), accent);
                QCOMPARE(badge.pixelColor(2, 26), badge.pixelColor(10, 26));
                QVERIFY(badge.pixelColor(10, 26).lightness() < 50);
                QVERIFY(std::any_of(dataFor(badge), dataFor(badge) + badge.width() * badge.height(),
                                    [](QRgb pixel) { return qGray(pixel) > 230; }));
                wl_buffer_send_release(buffer);
              }
            },
        .damage = [](wl_client*, wl_resource*, int, int, int, int) {},
        .set_input_region = [](wl_client*, wl_resource* r, wl_resource* region) { get(r).emptyInput = region; },
        .commit =
            [](wl_client*, wl_resource* r) {
              auto& s = get(r);
              if (!s.configured) {
                QVERIFY(s.emptyInput);
                QVERIFY(!s.attached);
                s.configured = true;
                zwlr_layer_surface_v1_send_configure(s.role, 42, s.reject ? 12 : s.width, 52);
              } else if (s.attached) {
                ++s.maps;
                if (s.output) wl_surface_send_enter(r, s.output);
              } else
                ++s.unmaps;
            }};
    wl_resource_set_implementation(surface, &requests, &get(compositor), nullptr);
  }

  static const QRgb* dataFor(const QImage& image) { return reinterpret_cast<const QRgb*>(image.constBits()); }

  static void layer(wl_client* client, wl_resource* shell, uint32_t id, wl_resource*, wl_resource* target,
                    uint32_t level, const char* scope) {
    auto& s = get(shell);
    QVERIFY(!target);
    QCOMPARE(level, uint32_t(ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY));
    QCOMPARE(QByteArray(scope), "holonight-screenshot-countdown");
    s.role = wl_resource_create(client, &zwlr_layer_surface_v1_interface, 1, id);
    static const struct zwlr_layer_surface_v1_interface requests{
        .set_size =
            [](wl_client*, wl_resource* r, uint32_t w, uint32_t h) {
              get(r).width = w;
              QCOMPARE(h, 52u);
            },
        .set_anchor = [](wl_client*, wl_resource*,
                         uint32_t a) { QCOMPARE(a, uint32_t(ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP)); },
        .set_exclusive_zone = [](wl_client*, wl_resource*, int z) { QCOMPARE(z, -1); },
        .set_margin =
            [](wl_client*, wl_resource*, int t, int r, int b, int l) {
              QCOMPARE(t, 20);
              QCOMPARE(r | b | l, 0);
            },
        .set_keyboard_interactivity = [](wl_client*, wl_resource*, uint32_t k) { QCOMPARE(k, 0u); },
        .ack_configure =
            [](wl_client*, wl_resource* r, uint32_t serial) {
              QCOMPARE(serial, 42u);
              get(r).ack = true;
            },
        .destroy = destroy};
    wl_resource_set_implementation(s.role, &requests, &s, [](wl_resource* r) { ++get(r).destroyed; });
  }

  void setup(bool shell = true) {
    int sockets[2];
    QCOMPARE(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets), 0);
    QVERIFY(wl_client_create(display, sockets[0]));
    qputenv("WAYLAND_SOCKET", QByteArray::number(sockets[1]));
    QObject::connect(&events, &QSocketNotifier::activated, &events, [this] {
      wl_event_loop_dispatch(loop, 0);
      wl_display_flush_clients(display);
    });
    QCOMPARE(wl_display_init_shm(display), 0);
    monitor =
        wl_global_create(display, &wl_output_interface, 1, this, [](wl_client* c, void* d, uint32_t, uint32_t id) {
          static_cast<Server*>(d)->output = wl_resource_create(c, &wl_output_interface, 1, id);
        });
    wl_global_create(display, &wl_compositor_interface, 1, this, [](wl_client* c, void* d, uint32_t, uint32_t id) {
      static const struct wl_compositor_interface requests{
          createSurface, [](wl_client* client, wl_resource*, uint32_t region) {
            static const struct wl_region_interface empty{.destroy = destroy};
            wl_resource_set_implementation(wl_resource_create(client, &wl_region_interface, 1, region), &empty, nullptr,
                                           nullptr);
          }};
      wl_resource_set_implementation(wl_resource_create(c, &wl_compositor_interface, 1, id), &requests, d, nullptr);
    });
    if (shell)
      wl_global_create(display, &zwlr_layer_shell_v1_interface, 1, this,
                       [](wl_client* c, void* d, uint32_t, uint32_t id) {
                         static const struct zwlr_layer_shell_v1_interface requests{.get_layer_surface = layer};
                         wl_resource_set_implementation(wl_resource_create(c, &zwlr_layer_shell_v1_interface, 1, id),
                                                        &requests, d, nullptr);
                       });
  }
  ~Server() {
    events.setEnabled(false);
    wl_display_destroy_clients(display);
    wl_display_destroy(display);
  }
};
}  // namespace

class CountdownTest final : public QObject {
  Q_OBJECT
 private slots:
  void transitions() {
    QCOMPARE(Countdown::minimumDelay, 500);
    for (int ms : {0, 1, 16, 17, 100, 250, 499, 500, 999, 1000, 1001, 1500, 3000, 5000, 10000, INT_MAX}) {
      const auto step = countdownStep(ms);
      QCOMPARE(step.seconds, ms <= 16 ? 0 : int(std::ceil(ms / 1000.)));
      if (ms > 16) {
        QVERIFY(step.nextMs > 0);
        QCOMPARE(countdownStep(ms - step.nextMs).seconds, step.seconds - 1);
      }
    }
    QCOMPARE(countdownStep(3000 - 2150).nextMs, 834);
  }

  void deadline() {
    Server server;
    server.setup();
    Source source;
    Countdown countdown(source, true);
    QElapsedTimer elapsed;
    elapsed.start();
    countdown.begin(500, {}, nullptr);
    CaptureController controller(countdown, 500ms, CursorPolicy::Include);
    QSignalSpy failed(&controller, &CaptureController::failed);
    QTRY_COMPARE(server.maps, 1);
    QCOMPARE(server.width, 112);
    QTRY_VERIFY_WITH_TIMEOUT(source.starts || failed.count(), 750);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(source.starts, 1);
    QVERIFY(elapsed.elapsed() >= 500);
    QCOMPARE(server.unmaps, 1);
    QCOMPARE(server.destroyed, 0);
    emit source.failed("target closed");
    QCOMPARE(failed.first().first().toString(), "target closed");
    QTRY_COMPARE(server.destroyed, 1);
  }

  void cancellationBeforeDiscovery() {
    Source source;
    Countdown countdown(source, true);
    countdown.begin(INT_MAX, {}, nullptr);
    countdown.cancel();
    QCoreApplication::processEvents();
    QVERIFY(source.canceled);
    QCOMPARE(source.starts, 0);
  }

  void missingSelectedOutput() {
    Source source;
    Countdown countdown(source, true);
    countdown.begin(500, QPointer<QScreen>(), nullptr);
    QCoreApplication::processEvents();
    countdown.start(CursorPolicy::Include);
    QCOMPARE(source.starts, 1);
  }

  void unconfirmed() {
    for (bool desktop : {true, false}) {
      Server server;
      server.setup();
      Source source;
      Countdown countdown(source, desktop);
      QSignalSpy failed(&countdown, &Countdown::failed);
      countdown.begin(INT_MAX, {}, nullptr);
      QTRY_COMPARE(server.maps, 1);
      QVERIFY(server.width > 112);
      server.events.setEnabled(false);
      countdown.start(CursorPolicy::Include);
      QCOMPARE(failed.count(), desktop ? 1 : 0);
      QCOMPARE(source.starts, desktop ? 0 : 1);
    }
  }
  void lateAcknowledgement() {
    Server server;
    server.setup();
    Source source;
    Countdown countdown(source, true);
    QSignalSpy failed(&countdown, &Countdown::failed);
    countdown.begin(500, {}, nullptr);
    QTRY_COMPARE(server.maps, 1);
    server.events.setEnabled(false);
    // Delay server dispatch past the actual deadline, then let the sync arrive
    // before invoking the acquisition gate as a late controller callback would.
    QTest::qWait(510);
    server.events.setEnabled(true);
    QTRY_COMPARE(server.unmaps, 1);
    QCoreApplication::processEvents();
    countdown.start(CursorPolicy::Include);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(source.starts, 0);
  }

  void fallback() {
    for (bool shell : {false, true}) {
      Server server;
      server.reject = true;
      server.setup(shell);
      Source source;
      Countdown countdown(source, true);
      countdown.begin(3000, {}, nullptr);
      QTRY_VERIFY(server.output);
      if (shell) QTRY_VERIFY(server.configured);
      countdown.start(CursorPolicy::Include);
      QCOMPARE(source.starts, 1);
      QCOMPARE(server.maps, 0);
    }
  }
  void removal() {
    for (bool cancel : {false, true}) {
      Server server;
      server.setup();
      Source source;
      Countdown countdown(source, true);
      countdown.begin(3000, {}, nullptr);
      QTRY_COMPARE(server.maps, 1);
      if (cancel) {
        countdown.cancel();
        QVERIFY(source.canceled);
        QTRY_COMPARE(server.destroyed, 1);
      } else {
        wl_global_remove(server.monitor);
        wl_display_flush_clients(server.display);
        QTRY_COMPARE(server.unmaps, 1);
        countdown.start(CursorPolicy::Include);
        QCOMPARE(source.starts, 1);
      }
      QCOMPARE(server.unmaps, 1);
    }
  }
  void loss() {
    Server server;
    server.setup();
    Source source;
    Countdown countdown(source, false);
    QSignalSpy failed(&countdown, &Countdown::failed);
    countdown.begin(3000, {}, nullptr);
    QTRY_COMPARE(server.maps, 1);
    wl_display_destroy_clients(server.display);
    QCoreApplication::processEvents();
    countdown.start(CursorPolicy::Include);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(source.starts, 0);
  }
};
QTEST_GUILESS_MAIN(CountdownTest)
#include "countdown_test.moc"
