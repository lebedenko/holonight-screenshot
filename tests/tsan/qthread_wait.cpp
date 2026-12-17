#include <QThread>

#include <cstdio>

class Worker final : public QThread {
  void run() override {}
};

int main() {
  Worker worker;
  worker.start();
  const bool joined = worker.wait();
  std::fprintf(stderr, "wait returned %d\n", joined);
  return joined ? 0 : 1;
}
