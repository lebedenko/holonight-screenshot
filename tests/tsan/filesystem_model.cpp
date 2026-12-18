#include <QFileSystemModel>
#include <QGuiApplication>

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  for (int i = 0; i < 100; ++i) {
    QFileSystemModel model;
    app.processEvents();
  }
}
