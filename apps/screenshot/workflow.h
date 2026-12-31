#pragma once

#include "capture_session.h"
#include "countdown_surface.h"
#include "desktop_acquisition.h"
#include "editor_document.h"

#include <QAbstractListModel>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QSortFilterProxyModel>
#include <QVariantList>

#include <memory>
#include <optional>

class QDBusMessage;
class QQmlApplicationEngine;
class QWindow;

namespace screenshot {

class CaptureController;
class Countdown;
class RegionOverlay;
class EditorExport;

struct Options {
  QString path;
  int delayMs = 0;
  bool noCountdown = false;
  CursorPolicy cursor = CursorPolicy::Exclude;
  std::optional<CaptureTarget> target;
  bool list = false;
  bool editor = false;
  bool decorations = false;
};

class WindowPickerModel final : public QAbstractListModel {
 public:
  int rowCount(const QModelIndex& parent = {}) const override;
  QVariant data(const QModelIndex& index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;

  void reconcile(const QList<CaptureWindow>& windows);
  int rowForId(const QString& id) const;

  enum Role { WindowId = Qt::UserRole, Title, AppName, AppIcon };

 private:
  struct Row {
    CaptureWindow window;
    QString appName;
    QString appIcon;
  };
  QList<Row> rows_;
};

class WindowPickerFilter final : public QSortFilterProxyModel {
 public:
  void setQuery(const QString& query);

 private:
  bool filterAcceptsRow(int row, const QModelIndex& parent) const override;
  QString query_;
};

class Workflow final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString page READ page NOTIFY pageChanged)
  Q_PROPERTY(QVariantList modes READ modes NOTIFY modesChanged)
  Q_PROPERTY(int delayMs READ delayMs WRITE setDelayMs NOTIFY preferencesChanged)
  Q_PROPERTY(bool includeCursor READ includeCursor WRITE setIncludeCursor NOTIFY preferencesChanged)
  Q_PROPERTY(bool includeDecorations READ includeDecorations WRITE setIncludeDecorations NOTIFY preferencesChanged)
  Q_PROPERTY(bool decorationsAvailable READ decorationsAvailable NOTIFY modesChanged)
  Q_PROPERTY(QString target READ target NOTIFY modesChanged)
  Q_PROPERTY(QAbstractItemModel* windows READ windows CONSTANT)
  Q_PROPERTY(QString windowSearch READ windowSearch WRITE setWindowSearch NOTIFY windowSearchChanged)
  Q_PROPERTY(int unfilteredWindowCount READ unfilteredWindowCount NOTIFY unfilteredWindowCountChanged)
  Q_PROPERTY(QString selectedWindow READ selectedWindow NOTIFY selectionChanged)
  Q_PROPERTY(QString message READ message NOTIFY messageChanged)
  Q_PROPERTY(bool exporting READ exporting NOTIFY exportingChanged)
  Q_PROPERTY(bool saving READ saving NOTIFY exportingChanged)
  Q_PROPERTY(bool fixedSavePath READ fixedSavePath CONSTANT)
  Q_PROPERTY(bool openEditor READ openEditor WRITE setOpenEditor NOTIFY preferencesChanged)
  Q_PROPERTY(bool colorPickPending READ colorPickPending NOTIFY colorPickPendingChanged)
  Q_PROPERTY(QObject* document READ document CONSTANT)
  Q_PROPERTY(
      bool toolSettingsVisible READ toolSettingsVisible WRITE setToolSettingsVisible NOTIFY toolSettingsVisibleChanged)

 public:
  explicit Workflow(Options options);
  ~Workflow() override;
  void start();
  const QString& page() const { return page_; }
  QVariantList modes() const;
  QString target() const;
  int delayMs() const { return options_.delayMs; }
  bool includeCursor() const { return options_.cursor == CursorPolicy::Include; }
  bool includeDecorations() const { return options_.decorations; }
  bool decorationsAvailable() const { return ready_ && session_.capabilities().decorations; }
  void setIncludeDecorations(bool include);
  void setDelayMs(int delay);
  void setIncludeCursor(bool include);
  QAbstractItemModel* windows() { return &filteredWindows_; }
  const QString& windowSearch() const { return windowSearch_; }
  void setWindowSearch(const QString& search);
  int unfilteredWindowCount() const { return windows_.rowCount(); }
  const QString& selectedWindow() const { return selectedWindow_; }
  const QString& message() const { return message_; }
  bool fixedSavePath() const { return !options_.path.isEmpty(); }
  bool openEditor() const { return options_.editor; }
  void setOpenEditor(bool open);
  QObject* document() { return &document_; }
  Q_INVOKABLE void selectMode(const QString& name);
  Q_INVOKABLE void startCapture();
  Q_INVOKABLE void selectWindow(const QString& id);
  Q_INVOKABLE int selectedWindowRow() const { return visibleWindowRow(selectedWindow_); }
  Q_INVOKABLE void moveSelection(int offset);
  Q_INVOKABLE void confirmWindow();
  Q_INVOKABLE void cancelPicker();
  Q_INVOKABLE void closeWindow();
  Q_INVOKABLE void discardEditorChanges();
  bool toolSettingsVisible() const { return toolSettingsVisible_; }
  void setToolSettingsVisible(bool visible);
  Q_INVOKABLE void showEditorWindow(QWindow* window);
  bool exporting() const { return export_ != nullptr; }
  bool saving() const;
  Q_INVOKABLE void setEditorDialogOpen(bool open);
  Q_INVOKABLE void copy();
  Q_INVOKABLE void save();
  bool colorPickPending() const { return !colorPickPath_.isEmpty(); }
  Q_INVOKABLE void pickScreenColor();
  Q_INVOKABLE void cancelColorPick();

 signals:
  void exportingChanged();
  void pageChanged();
  void modesChanged();
  void preferencesChanged();
  void windowSearchChanged();
  void unfilteredWindowCountChanged();
  void selectionChanged();
  void messageChanged();
  void editorCloseConfirmationRequested();
  void toolSettingsVisibleChanged();
  void colorPickPendingChanged();
  void screenColorPicked(const QColor& color);
  void screenColorPickFailed();

 private slots:
  void colorPickResponse(uint response, const QVariantMap& results, const QDBusMessage& message);

 private:
  bool eventFilter(QObject* watched, QEvent* event) override;
  bool subscribeColorPick(const QString& path);
  void clearColorPick();
  bool loadUi();
  void loadPreferences();
  void restoreTarget();
  QList<CaptureWindow> pickableWindows() const;
  void refreshPicker();
  int visibleWindowRow(const QString& id) const;
  void validateSelection();
  void setSelectedWindow(const QString& id);
  void captureAfterHide(const QString& id = {});
  void capture(const QString& id, CountdownOutput output = {});
  void captured(const CaptureFrame& frame);
  void handleResult(const QImage& image, bool openEditorForCapture = false);
  void releaseCapture();
  void failed(const QString& reason);
  void canceled();
  void startExport(const QString& path);
  void finishExport();
  void setPage(const QString& page);
  void setMessage(const QString& message);

  Options options_;
  const Config config_;
  bool launcher_;
  bool ready_ = false;
  bool busy_ = false;
  std::unique_ptr<EditorExport> export_;
  bool closePending_ = false;
  bool editorDialogOpen_ = false;
  bool choosingPath_ = false;
  bool toolSettingsVisible_ = true;
  QString savedTarget_;
  QString page_;
  QString message_;
  QString selectedWindow_;
  QString colorPickPath_;
  CaptureSession session_;
  WindowPickerModel windows_;
  WindowPickerFilter filteredWindows_;
  QString windowSearch_;
  EditorDocument document_;
  std::unique_ptr<QQmlApplicationEngine> engine_;
  QWindow* window_ = nullptr;
  QWindow* pickerWindow_ = nullptr;
  std::optional<QPointF> pickerEntryPosition_;
  std::unique_ptr<DesktopAcquisition> acquisition_;
  std::unique_ptr<Countdown> countdown_;
  std::unique_ptr<CaptureController> controller_;
  std::unique_ptr<RegionOverlay> overlay_;
};

}  // namespace screenshot
