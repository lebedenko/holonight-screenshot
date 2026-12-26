#pragma once

#include "countdown_surface.h"
#include "desktop_acquisition.h"

#include <QDeadlineTimer>
#include <QTimer>

namespace screenshot {

struct CountdownStep {
  int seconds;
  int nextMs;
};

constexpr CountdownStep countdownStep(qint64 remaining) {
  constexpr int lead = 16;
  if (remaining <= lead) return {};
  const int seconds = int((remaining + 999) / 1000);
  return {seconds, int(remaining - (seconds == 1 ? lead : (seconds - 1) * 1000LL))};
}

class Countdown final : public DesktopAcquisition {
 public:
  static constexpr int minimumDelay = 500;
  Countdown(std::unique_ptr<DesktopAcquisition> source, bool desktop);
  void begin(int delay, CountdownOutput output, QObject* appearance);
  void start(CursorPolicy cursor) override;
  void cancel() override;

 private:
  void update();
  std::unique_ptr<DesktopAcquisition> source_;
  bool desktop_;
  QDeadlineTimer deadline_;
  QTimer tick_;
  std::unique_ptr<CountdownSurface> surface_;
};

}  // namespace screenshot
