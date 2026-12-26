#include "countdown_surface.h"

#include "fractional-scale-client.h"
#include "layer-shell-client.h"
#include "viewporter-client.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QSet>
#include <QSocketNotifier>
#include <QTimer>
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qscreen_platform.h>

#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

namespace screenshot {
namespace {
constexpr int height = 52;
constexpr int advance = 20;

void paint(QImage& image, int width, int seconds, QObject* appearance) {
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(double(image.width()) / width, double(image.height()) / height);
  QColor background(18, 23, 31), ink(Qt::white), accent(0x5e, 0xa2, 0xff);
  if (qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
    const auto palette = QGuiApplication::palette();
    background = palette.window().color();
    ink = palette.windowText().color();
    accent = palette.accent().color();
    if (appearance) {
      const auto elevated = appearance->property("countdownBackground").value<QColor>();
      const auto text = appearance->property("countdownText").value<QColor>();
      const auto outline = appearance->property("countdownAccent").value<QColor>();
      if (elevated.isValid()) background = elevated;
      if (text.isValid()) ink = text;
      if (outline.isValid()) accent = outline;
    }
  }
  // Inset the centered stroke to preserve the badge's outer radius and bounds.
  p.setPen(QPen(accent, 2));
  p.setBrush(background);
  p.drawRoundedRect(QRectF(1, 1, width - 2, height - 2), 11, 11);
  const auto number = QString::number(seconds);
  p.translate((width - 44 - advance * number.size()) / 2., 10);
  p.setBrush(Qt::NoBrush);
  p.save();
  // icons/capture.svg in its original 24-unit view box, without a GUI icon engine.
  p.scale(32. / 24, 32. / 24);
  p.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPolygon(QPolygonF{{4, 8}, {8, 8}, {10, 5}, {14, 5}, {16, 8}, {20, 8}, {20, 19}, {4, 19}});
  p.drawEllipse(QPointF(12, 13), 3, 3);
  p.restore();
  p.translate(47, 3);
  p.setPen(QPen(ink, 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  // Fixed advances, with no font database dependency under QCoreApplication.
  for (auto digit : number) {
    QPainterPath path;
    switch (digit.digitValue()) {
      case 0:
        path.addRoundedRect(QRectF(0, 0, 14, 26), 7, 7);
        break;
      case 1:
        path.moveTo(1, 5);
        path.lineTo(8, 0);
        path.lineTo(8, 26);
        path.moveTo(2, 26);
        path.lineTo(14, 26);
        break;
      case 2:
        path.moveTo(0, 5);
        path.cubicTo(3, -4, 18, 0, 13, 10);
        path.lineTo(0, 26);
        path.lineTo(14, 26);
        break;
      case 3:
        path.moveTo(0, 3);
        path.cubicTo(11, -6, 21, 11, 6, 12);
        path.cubicTo(21, 12, 13, 33, 0, 23);
        break;
      case 4:
        path.moveTo(11, 26);
        path.lineTo(11, 0);
        path.lineTo(-1, 18);
        path.lineTo(15, 18);
        break;
      case 5:
        path.moveTo(13, 0);
        path.lineTo(1, 0);
        path.lineTo(0, 12);
        path.cubicTo(18, 3, 19, 33, 0, 24);
        break;
      case 6:
        path.addEllipse(QRectF(0, 11, 14, 15));
        path.moveTo(0, 18);
        path.quadTo(0, 0, 12, 0);
        break;
      case 7:
        path.moveTo(0, 0);
        path.lineTo(14, 0);
        path.lineTo(3, 26);
        break;
      case 8:
        path.addEllipse(QRectF(1, 0, 12, 12));
        path.addEllipse(QRectF(0, 12, 14, 14));
        break;
      case 9:
        path.addEllipse(QRectF(0, 0, 14, 15));
        path.moveTo(14, 8);
        path.quadTo(14, 26, 2, 26);
        break;
    }
    p.drawPath(path);
    p.translate(advance, 0);
  }
}
}  // namespace

struct CountdownSurface::State : QObject {
  CountdownOutput output;
  int width;
  QPointer<QObject> appearance;
  std::function<void()> repaint;
  wl_display* display = nullptr;
  bool owned = false;
  QSocketNotifier* reader = nullptr;
  QSocketNotifier* writer = nullptr;
  wl_registry* registry = nullptr;
  wl_callback* sync = nullptr;
  wl_compositor* compositor = nullptr;
  wl_shm* shm = nullptr;
  zwlr_layer_shell_v1* shell = nullptr;
  wp_viewporter* viewporter = nullptr;
  wp_fractional_scale_manager_v1* manager = nullptr;
  wp_fractional_scale_v1* fractional = nullptr;
  wp_viewport* viewport = nullptr;
  wl_surface* surface = nullptr;
  zwlr_layer_surface_v1* role = nullptr;
  QHash<uint32_t, wl_output*> outputs;
  QHash<wl_output*, int> scales;
  wl_output* current = nullptr;
  QSet<wl_buffer*> pending;
  int integerScale = 1;
  uint32_t preferred = 0;
  QDeadlineTimer deadline;
  bool late = false;
  bool configured = false;
  bool mapped = false;
  bool stopped = false;
  bool lost = false;
  bool retiring = false;

  State(CountdownOutput target, int digits, QObject* colors, std::function<void()> update)
      : output(target), width(qMax(112, 84 + advance * digits)), appearance(colors), repaint(std::move(update)) {}

  void flush() {
    if (!display || lost) return;
    const int result = wl_display_flush(display);
    if (result < 0 && errno != EAGAIN) lost = true;
    if (writer) writer->setEnabled(result < 0 && !lost);
  }

  void init() {
    if (output && !*output) return;
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
      auto* wayland = app->nativeInterface<QNativeInterface::QWaylandApplication>();
      if (!wayland) return;
      display = wayland->display();
      connect(app, &QGuiApplication::screenRemoved, this, [this](QScreen* s) {
        if (output && *output == s) dismiss();
      });
    } else {
      display = wl_display_connect(nullptr);
      if (!display) return;
      owned = true;
      const auto fd = wl_display_get_fd(display);
      reader = new QSocketNotifier(fd, QSocketNotifier::Read, this);
      writer = new QSocketNotifier(fd, QSocketNotifier::Write, this);
      connect(writer, &QSocketNotifier::activated, this, [this] { flush(); });
      connect(reader, &QSocketNotifier::activated, this, [this] {
        if (wl_display_dispatch(display) < 0) {
          lost = true;
          reader->setEnabled(false);
          writer->setEnabled(false);
        } else
          flush();
      });
    }
    registry = wl_display_get_registry(display);
    static constexpr wl_registry_listener globals{
        [](void* data, wl_registry* r, uint32_t name, const char* type, uint32_t version) {
          auto& self = *static_cast<State*>(data);
          if (self.stopped) return;
          auto bind = [&](auto*& object, const wl_interface& interface, uint32_t limit = 1) {
            if (!object && !strcmp(type, interface.name))
              object = static_cast<std::remove_reference_t<decltype(object)>>(
                  wl_registry_bind(r, name, &interface, qMin(limit, version)));
          };
          bind(self.compositor, wl_compositor_interface, 6);
          bind(self.shm, wl_shm_interface);
          bind(self.shell, zwlr_layer_shell_v1_interface, 3);
          bind(self.viewporter, wp_viewporter_interface);
          bind(self.manager, wp_fractional_scale_manager_v1_interface);
          if (self.owned && !strcmp(type, wl_output_interface.name)) {
            auto*& o = self.outputs[name];
            bind(o, wl_output_interface, 2);
            static constexpr wl_output_listener listener{
                [](void*, wl_output*, int, int, int, int, int, const char*, const char*, int) {},
                [](void*, wl_output*, uint32_t, int, int, int) {},
                [](void*, wl_output*) {},
                [](void* d, wl_output* out, int scale) {
                  auto& s = *static_cast<State*>(d);
                  s.scales[out] = scale;
                  if (s.current == out) s.rescale(scale);
                },
                nullptr,
                nullptr};
            wl_output_add_listener(o, &listener, data);
          }
        },
        [](void* data, wl_registry*, uint32_t name) {
          auto& self = *static_cast<State*>(data);
          if (auto* out = self.outputs.take(name)) {
            if (self.current == out) self.dismiss();
            self.scales.remove(out);
            wl_output_destroy(out);
          }
        }};
    wl_registry_add_listener(registry, &globals, this);
    barrier();
  }

  void barrier() {
    sync = wl_display_sync(display);
    static constexpr wl_callback_listener done{[](void* data, wl_callback* callback, uint32_t) {
      auto& self = *static_cast<State*>(data);
      wl_callback_destroy(callback);
      self.sync = nullptr;
      if (self.stopped) {
        self.late = self.mapped && self.deadline.hasExpired();
        self.mapped = false;
        if (self.retiring) self.deleteLater();
      } else
        self.create();
    }};
    wl_callback_add_listener(sync, &done, this);
    flush();
  }

  void rescale(int scale) {
    if (scale > 0 && scale != integerScale) {
      integerScale = scale;
      if (configured && !preferred && !stopped) repaint();
    }
  }

  void create() {
    if (!compositor || !shm || !shell) return;
    wl_output* target = nullptr;
    if (output) {
      auto* native = *output ? (*output)->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
      if (!native || !(target = native->output())) return;
      integerScale = qCeil((*output)->devicePixelRatio());
    }
    surface = wl_compositor_create_surface(compositor);
    static constexpr wl_surface_listener events{
        [](void* d, wl_surface*, wl_output* o) {
          auto& s = *static_cast<State*>(d);
          s.current = o;
          if (s.scales.contains(o)) s.rescale(s.scales.value(o));
        },
        [](void* d, wl_surface*, wl_output* o) {
          auto& s = *static_cast<State*>(d);
          if (s.current == o) s.dismiss();
        },
        [](void* d, wl_surface*, int scale) { static_cast<State*>(d)->rescale(scale); },
        [](void*, wl_surface*, uint32_t) {}};
    wl_surface_add_listener(surface, &events, this);
    if (manager && viewporter) {
      viewport = wp_viewporter_get_viewport(viewporter, surface);
      wp_viewport_set_destination(viewport, width, height);
      fractional = wp_fractional_scale_manager_v1_get_fractional_scale(manager, surface);
      static constexpr wp_fractional_scale_v1_listener scale{[](void* d, wp_fractional_scale_v1*, uint32_t value) {
        auto& s = *static_cast<State*>(d);
        if (value && value != s.preferred) {
          s.preferred = value;
          if (s.configured && !s.stopped) s.repaint();
        }
      }};
      wp_fractional_scale_v1_add_listener(fractional, &scale, this);
    }
    auto* region = wl_compositor_create_region(compositor);
    wl_surface_set_input_region(surface, region);
    wl_region_destroy(region);
    role = zwlr_layer_shell_v1_get_layer_surface(shell, surface, target, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
                                                 "holonight-screenshot-countdown");
    static constexpr zwlr_layer_surface_v1_listener eventsLayer{
        [](void* d, zwlr_layer_surface_v1* layer, uint32_t serial, uint32_t w, uint32_t h) {
          auto& s = *static_cast<State*>(d);
          if (s.stopped) return;
          if ((w && w != uint32_t(s.width)) || (h && h != height)) return s.dismiss();
          zwlr_layer_surface_v1_ack_configure(layer, serial);
          if (s.configured) return;
          // Avoid flashing a badge when discovery consumed nearly the entire delay.
          if (s.deadline.remainingTime() < 100) return s.dismiss();
          s.configured = true;
          s.repaint();
        },
        [](void* d, zwlr_layer_surface_v1*) { static_cast<State*>(d)->dismiss(); }};
    zwlr_layer_surface_v1_add_listener(role, &eventsLayer, this);
    zwlr_layer_surface_v1_set_size(role, width, height);
    zwlr_layer_surface_v1_set_anchor(role, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP);
    zwlr_layer_surface_v1_set_margin(role, 20, 0, 0, 0);
    zwlr_layer_surface_v1_set_keyboard_interactivity(role, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    zwlr_layer_surface_v1_set_exclusive_zone(role, -1);
    wl_surface_commit(surface);
    flush();
  }

  void show(int seconds) {
    if (!configured || stopped || lost || seconds <= 0) return;
    const double scale = preferred ? preferred / 120. : integerScale;
    if (scale > 16 || pending.size() >= 3) return dismiss();
    const int w = qRound(width * scale), h = qRound(height * scale);
    const int bytes = w * h * 4;
    const int fd = memfd_create("countdown", MFD_CLOEXEC);
    if (fd < 0) return dismiss();
    auto* pixels =
        ftruncate(fd, bytes) == 0 ? mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    if (pixels == MAP_FAILED) {
      close(fd);
      return dismiss();
    }
    {
      QImage image(static_cast<uchar*>(pixels), w, h, QImage::Format_ARGB32_Premultiplied);
      paint(image, width, seconds, appearance);
    }
    munmap(pixels, bytes);
    auto* pool = wl_shm_create_pool(shm, fd, bytes);
    close(fd);
    auto* buffer = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    pending.insert(buffer);
    static constexpr wl_buffer_listener release{[](void* d, wl_buffer* b) {
      if (d) static_cast<State*>(d)->pending.remove(b);
      wl_buffer_destroy(b);
    }};
    wl_buffer_add_listener(buffer, &release, this);
    if (!viewport && wl_surface_get_version(surface) >= 3) wl_surface_set_buffer_scale(surface, integerScale);
    wl_surface_attach(surface, buffer, 0, 0);
    wl_surface_damage(surface, 0, 0, width, height);
    wl_surface_commit(surface);
    mapped = true;
    flush();
  }

  void dismiss() {
    if (stopped) return;
    stopped = true;
    if (!mapped || lost) return;
    wl_surface_attach(surface, nullptr, 0, 0);
    wl_surface_commit(surface);
    barrier();
  }

  ~State() override {
    dismiss();
    if (sync) wl_callback_destroy(sync);
    if (fractional) wp_fractional_scale_v1_destroy(fractional);
    if (viewport) wp_viewport_destroy(viewport);
    if (role) zwlr_layer_surface_v1_destroy(role);
    if (surface) wl_surface_destroy(surface);
    // Qt may dispatch a late release after the workflow is gone. The compositor
    // owns its SHM reference and the release handler needs no live State.
    for (auto* buffer : pending) {
      if (owned)
        wl_proxy_destroy(reinterpret_cast<wl_proxy*>(buffer));
      else
        wl_buffer_set_user_data(buffer, nullptr);
    }
    for (auto* out : outputs) wl_output_destroy(out);
    if (manager) wp_fractional_scale_manager_v1_destroy(manager);
    if (viewporter) wp_viewporter_destroy(viewporter);
    if (shell) {
      if (zwlr_layer_shell_v1_get_version(shell) >= ZWLR_LAYER_SHELL_V1_DESTROY_SINCE_VERSION)
        zwlr_layer_shell_v1_destroy(shell);
      else
        wl_proxy_destroy(reinterpret_cast<wl_proxy*>(shell));
    }
    if (shm) wl_shm_destroy(shm);
    if (compositor) wl_compositor_destroy(compositor);
    if (registry) wl_registry_destroy(registry);
    flush();
    if (owned) {
      delete reader;
      delete writer;
      wl_display_disconnect(display);
    }
  }
};

CountdownSurface::CountdownSurface(CountdownOutput output, int digits, QObject* appearance, QDeadlineTimer deadline,
                                   std::function<void()> repaint)
    : state_(std::make_unique<State>(output, digits, appearance, std::move(repaint))) {
  state_->deadline = deadline;
  state_->init();
}
CountdownSurface::~CountdownSurface() {
  state_->dismiss();
  // Closing a private socket immediately can discard the final null commit.
  // Drain it asynchronously even if cancellation destroys the controller.
  if (state_->owned && state_->mapped && !disconnected()) {
    auto* retiring = state_.release();
    retiring->retiring = true;
    retiring->repaint = {};
    retiring->setParent(QCoreApplication::instance());
    // Bound cleanup for a stalled server. This timeout never authorizes capture.
    QTimer::singleShot(1000, retiring, &QObject::deleteLater);
  }
}
void CountdownSurface::show(int seconds) { state_->show(seconds); }
void CountdownSurface::dismiss() { state_->dismiss(); }
bool CountdownSurface::removed() const { return !state_->mapped && !state_->late; }
bool CountdownSurface::disconnected() const {
  return state_->lost || (state_->display && wl_display_get_error(state_->display));
}
}  // namespace screenshot
