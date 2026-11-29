#pragma once

#include "capture_session.h"
#include "desktop_acquisition.h"
#include "editor_document.h"

#include <QImage>
#include <QObject>
#include <QVariantList>

#include <memory>
#include <optional>

class QDBusMessage;
class QQmlApplicationEngine;
class QWindow;

namespace screenshot {

class CaptureController;
class GrimAcquisition;
class RegionOverlay;

struct Options {
  QString path;
  int delayMs = 0;
  CursorPolicy cursor = CursorPolicy::Exclude;
  std::optional<CaptureTarget> target;
  bool list = false;
  bool editor = false;
};

class Workflow final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString page READ page NOTIFY pageChanged)
  Q_PROPERTY(QVariantList modes READ modes NOTIFY modesChanged)
  Q_PROPERTY(int delayMs READ delayMs WRITE setDelayMs NOTIFY preferencesChanged)
  Q_PROPERTY(bool includeCursor READ includeCursor WRITE setIncludeCursor NOTIFY preferencesChanged)
  Q_PROPERTY(QString target READ target NOTIFY modesChanged)
  Q_PROPERTY(QVariantList windows READ windows NOTIFY windowsChanged)
  Q_PROPERTY(QString selectedWindow READ selectedWindow NOTIFY selectionChanged)
  Q_PROPERTY(QString message READ message NOTIFY messageChanged)
  Q_PROPERTY(bool fixedSavePath READ fixedSavePath CONSTANT)
  Q_PROPERTY(bool openEditor READ openEditor WRITE setOpenEditor NOTIFY preferencesChanged)
  Q_PROPERTY(bool colorPickPending READ colorPickPending NOTIFY colorPickPendingChanged)
  Q_PROPERTY(QObject* document READ document CONSTANT)

 public:
  explicit Workflow(Options options);
  ~Workflow() override;
  void start();
  const QString& page() const { return page_; }
  QVariantList modes() const;
  QString target() const;
  int delayMs() const { return options_.delayMs; }
  bool includeCursor() const { return options_.cursor == CursorPolicy::Include; }
  void setDelayMs(int delay);
  void setIncludeCursor(bool include);
  QVariantList windows() const;
  const QString& selectedWindow() const { return selectedWindow_; }
  const QString& message() const { return message_; }
  bool fixedSavePath() const { return !options_.path.isEmpty(); }
  bool openEditor() const { return options_.editor; }
  void setOpenEditor(bool open);
  QObject* document() { return &document_; }
  Q_INVOKABLE void selectMode(const QString& name);
  Q_INVOKABLE void startCapture();
  Q_INVOKABLE void selectWindow(const QString& id);
  Q_INVOKABLE void moveSelection(int offset);
  Q_INVOKABLE void confirmWindow();
  Q_INVOKABLE void cancelPicker();
  Q_INVOKABLE void closeWindow();
  Q_INVOKABLE void showEditorWindow(QWindow* window);
  Q_INVOKABLE void copy();
  Q_INVOKABLE void save();
  bool colorPickPending() const { return !colorPickPath_.isEmpty(); }
  Q_INVOKABLE void pickScreenColor();
  Q_INVOKABLE void cancelColorPick();

 signals:
  void pageChanged();
  void modesChanged();
  void preferencesChanged();
  void windowsChanged();
  void selectionChanged();
  void messageChanged();
  void colorPickPendingChanged();
  void screenColorPicked(const QColor& color);
  void screenColorPickFailed();

 private slots:
  void colorPickResponse(uint response, const QVariantMap& results, const QDBusMessage& message);

 private:
  bool subscribeColorPick(const QString& path);
  void clearColorPick();
  bool loadUi();
  void loadPreferences();
  void restoreTarget();
  QList<CaptureWindow> pickableWindows() const;
  void refreshPicker();
  void captureAfterHide(const QString& id = {});
  void capture(const QString& id);
  void captured(const CaptureFrame& frame);
  void handleResult(const QImage& image);
  void releaseCapture();
  void failed(const QString& reason);
  void canceled();
  void setPage(const QString& page);
  void setMessage(const QString& message);

  Options options_;
  const Config config_;
  bool launcher_;
  bool ready_ = false;
  bool busy_ = false;
  bool choosingPath_ = false;
  QString savedTarget_;
  QString page_;
  QString message_;
  QString selectedWindow_;
  QString colorPickPath_;
  CaptureSession session_;
  EditorDocument document_;
  std::unique_ptr<QQmlApplicationEngine> engine_;
  QWindow* window_ = nullptr;
  std::unique_ptr<GrimAcquisition> acquisition_;
  std::unique_ptr<CaptureController> controller_;
  std::unique_ptr<RegionOverlay> overlay_;
};

}  // namespace screenshot
