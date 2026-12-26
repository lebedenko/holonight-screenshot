#pragma once

#include <QDeadlineTimer>
#include <QPointer>
#include <QScreen>

#include <functional>
#include <memory>
#include <optional>

namespace screenshot {

// An absent output delegates placement to the compositor. A deleted one must never do so.
using CountdownOutput = std::optional<QPointer<QScreen>>;

class CountdownSurface {
 public:
  CountdownSurface(CountdownOutput output, int digits, QObject* appearance, QDeadlineTimer deadline,
                   std::function<void()> repaint);
  ~CountdownSurface();
  void show(int seconds);
  void dismiss();
  bool removed() const;
  bool disconnected() const;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace screenshot
