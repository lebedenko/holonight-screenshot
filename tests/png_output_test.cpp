#include "png_output.h"

#include <QApplication>
#include <QColorSpace>
#include <QFileDialog>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace screenshot;

class PngOutputTest final : public QObject {
  Q_OBJECT

 private slots:
  void init() { QVERIFY(qputenv("PATH", directory_.path().toLocal8Bit())); }
  void cleanup() { qputenv("PATH", originalPath_); }

  void helperFailures_data() {
    QTest::addColumn<QByteArray>("script");
    QTest::newRow("missing") << QByteArray();
    QTest::newRow("failed") << QByteArray("echo helper-error >&2\nexit 1\n");
    QTest::newRow("timeout") << QByteArray("exec /usr/bin/sleep 30\n");
  }

  void helperFailures() {
    QFETCH(QByteArray, script);
    if (!script.isEmpty()) {
      QVERIFY(installHelper(script));
    }
    QVERIFY(copyPng(image()).contains(QStringLiteral("wl-copy")));
    if (!script.isEmpty()) {
      QVERIFY(QFile::remove(directory_.filePath("wl-copy")));
    }
  }

  void copyAndSavePreservePixelsAndColorSpace_data() {
    QTest::addColumn<QImage>("expected");
    QTest::newRow("opaque") << image();
    QImage rgba(3, 1, QImage::Format_RGBA8888);
    rgba.setPixelColor(0, 0, QColor(22, 44, 66, 0));
    rgba.setPixelColor(1, 0, QColor(128, 64, 32, 128));
    rgba.setPixelColor(2, 0, Qt::red);
    QTest::newRow("untagged") << rgba;
    rgba.setColorSpace(QColorSpace::SRgb);
    QTest::newRow("sRGB") << rgba;
    rgba.setColorSpace(QColorSpace::DisplayP3);
    QTest::newRow("premultiplied") << rgba.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    auto wide = rgba.convertToFormat(QImage::Format_RGBA64);
    wide.setPixelColor(1, 0, QColor::fromRgba64(12345, 23456, 34567, 45678));
    QTest::newRow("rgba64") << wide;
  }

  void copyAndSavePreservePixelsAndColorSpace() {
    QFETCH(QImage, expected);
    const auto destination = directory_.filePath(QString::fromLatin1(QTest::currentDataTag()) + ".png");
    const auto clipboard = directory_.filePath("clipboard.png");
    QVERIFY(qputenv("SCREENSHOT_TEST_CLIPBOARD", clipboard.toLocal8Bit()));
    QVERIFY(
        installHelper("[ \"$*\" = '--type image/png' ] || exit 1\n"
                      "exec /usr/bin/cat > \"$SCREENSHOT_TEST_CLIPBOARD\"\n"));

    QFile original(destination);
    QVERIFY(original.open(QIODevice::ReadWrite));
    QCOMPARE(original.write("old"), 3);
    QVERIFY(original.seek(0));
    QCOMPARE(savePng(destination, expected), QString());
    QCOMPARE(original.readAll(), QByteArray("old"));
    QCOMPARE(copyPng(expected), QString());
    const auto format = expected.format() == QImage::Format_RGBA64 ? QImage::Format_RGBA64 : QImage::Format_RGBA8888;
    for (const auto& path : {destination, clipboard}) {
      const QImage decoded(path);
      QCOMPARE(decoded.convertToFormat(format), expected.convertToFormat(format));
      QCOMPARE(decoded.colorSpace(), expected.colorSpace());
    }
    QVERIFY(QFile::remove(directory_.filePath("wl-copy")));
  }

  void failedWriteAndDialogCancellationPreserveDestination() {
    const auto destination = directory_.filePath("existing.png");
    QFile existing(destination);
    QVERIFY(existing.open(QIODevice::WriteOnly));
    QCOMPARE(existing.write("existing data"), 13);
    existing.close();

    QVERIFY(!savePng(destination, {}).isEmpty());
    QVERIFY(!savePng(directory_.path(), image()).isEmpty());
    QTimer::singleShot(0, this, [] {
      auto* dialog = QApplication::activeModalWidget();
      if (dialog) {
        dialog->close();
      }
    });
    QCOMPARE(choosePngPath(directory_.path()), QString());

    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), QByteArray("existing data"));
  }

 private:
  bool installHelper(const QByteArray& script) {
    QFile helper(directory_.filePath("wl-copy"));
    const auto contents = "#!/bin/sh\n" + script;
    return helper.open(QIODevice::WriteOnly) && helper.write(contents) == contents.size() &&
           helper.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
  }

  static QImage image() {
    QImage image(2, 1, QImage::Format_RGB32);
    image.setColorSpace(QColorSpace::DisplayP3);
    image.setPixelColor(0, 0, Qt::red);
    image.setPixelColor(1, 0, Qt::blue);
    return image;
  }

  QTemporaryDir directory_;
  const QByteArray originalPath_ = qgetenv("PATH");
};

QTEST_MAIN(PngOutputTest)
#include "png_output_test.moc"
