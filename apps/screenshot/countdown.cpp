#include "countdown.h"

namespace screenshot {

Countdown::Countdown(std::unique_ptr<DesktopAcquisition> source, bool desktop)
    : source_(std::move(source)), desktop_(desktop) {
  connect(source_.get(), &DesktopAcquisition::captured, this, [this](const CaptureFrame& frame) {
    const bool lost = surface_ && surface_->disconnected();
    surface_.reset();
    if (lost)
      emit failed(QStringLiteral("Countdown Wayland connection was lost."));
    else
      emit captured(frame);
  });
  connect(source_.get(), &DesktopAcquisition::failed, this, [this](const QString& reason) {
    surface_.reset();
    emit failed(reason);
  });
  tick_.setSingleShot(true);
  tick_.setTimerType(Qt::PreciseTimer);
  connect(&tick_, &QTimer::timeout, this, &Countdown::update);
}

void Countdown::begin(int delay, CountdownOutput output, QObject* appearance) {
  deadline_.setRemainingTime(delay, Qt::PreciseTimer);
  QTimer::singleShot(0, this, [this, output, colors = QPointer(appearance), delay] {
    if (deadline_.remainingTime() < 100) return;
    const int digits = QString::number(countdownStep(delay).seconds).size();
    surface_ = std::make_unique<CountdownSurface>(output, digits, colors, deadline_, [this] { update(); });
    update();
  });
}

void Countdown::update() {
  const auto step = countdownStep(deadline_.remainingTime());
  if (!step.seconds) {
    surface_->dismiss();
    return;
  }
  tick_.start(step.nextMs);
  surface_->show(step.seconds);
}

void Countdown::start(CursorPolicy cursor) {
  tick_.stop();
  deadline_ = QDeadlineTimer();
  if (surface_) {
    surface_->dismiss();
    if (surface_->disconnected() || (desktop_ && !surface_->removed())) {
      const auto reason =
          surface_->disconnected()
              ? QStringLiteral("Countdown Wayland connection was lost.")
              : QStringLiteral("The compositor did not acknowledge hiding the countdown before capture.");
      surface_.reset();
      emit failed(reason);
      return;
    }
  }
  source_->start(cursor);
}

void Countdown::cancel() {
  tick_.stop();
  deadline_ = QDeadlineTimer();
  surface_.reset();
  source_->cancel();
}

}  // namespace screenshot
