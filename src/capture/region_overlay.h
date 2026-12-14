#pragma once

#include "region_selection.h"

#include <QPointer>
#include <QTimer>

#include <memory>
#include <vector>

class QQuickItem;
class QQuickView;
class QScreen;

namespace screenshot {

class GrimAcquisition;

class RegionOverlay final : public QObject {
  Q_OBJECT
 public:
  enum class Mode { Cli, Share, PickColor, SelectArea, Desktop, Choice, SelectionOnly, SelectionWithEditor };
  RegionOverlay(CaptureFrame frame, GrimAcquisition& acquisition, Mode mode = Mode::Cli);
  RegionOverlay(CaptureFrame frame, GrimAcquisition& acquisition, Mode mode, QString appName);
  ~RegionOverlay() override;
  void cancel();
  void open();

  enum class Action { Copy, Save, Share, PickColor, Select, OpenEditor };
  Q_ENUM(Action)

 signals:
  void selected(screenshot::RegionOverlay::Action action, const QImage& crop);
  void colorPicked(const QColor& color);
  void canceled();
  void failed(const QString& reason);

 private:
  friend class RegionOverlayTest;

  bool eventFilter(QObject* watched, QEvent* event) override;
  void openViews();
  void showLoadedViews();
  bool checkReadiness(bool recoveryExpired = false);
  void verifyConfirmation();
  void retireViews();
  void redraw();
  QColor updatePicker(QQuickItem* preview, QPointF point, QPointF localPoint);
  void undo();
  void setDesktop(bool desktop);
  bool selectionOnly() const;
  Action primarySelectionAction() const;
  void confirm(Action action);
  void finish(QImage crop = {}, const QString& error = {}, QColor color = {});

  struct Surface {
    QScreen* screen = nullptr;
    QPointer<QQuickItem> preview;
    OutputGeometry output{};
    std::unique_ptr<QQuickView> view;
    bool coverageLost = false;
  };

  Mode mode_;
  QString appName_;
  bool desktop_;
  QColor pickedColor_;
  QPointer<QQuickItem> pickerPreview_;
  std::optional<CaptureFrame> frame_;
  GrimAcquisition& acquisition_;
  RegionSelection selection_;
  std::vector<Surface> surfaces_;
  QPointer<QQuickView> dragView_;
  QTimer timeout_;
  QTimer layoutTimer_;
  QTimer recoveryTimer_;
  std::optional<Action> pendingAction_;
  enum class LayoutCheck { Idle, Polling, Confirming };
  LayoutCheck layoutCheck_ = LayoutCheck::Idle;
  bool opening_ = false;
  bool groupShown_ = false;
  bool closing_ = false;
  bool ready_ = false;
  bool finished_ = false;
};

}  // namespace screenshot
