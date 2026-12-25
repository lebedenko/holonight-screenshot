#pragma once

#include "config.h"

#include <QFont>
#include <QImage>
#include <QObject>
#include <QPolygonF>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <optional>

namespace screenshot {

class EditorDocument final : public QObject {
  Q_OBJECT
  Q_PROPERTY(int revision READ revision NOTIFY changed)
  Q_PROPERTY(int tool READ tool WRITE setTool NOTIFY changed)
  Q_PROPERTY(int propertyTool READ propertyTool NOTIFY changed)
  Q_PROPERTY(QVariantMap properties READ properties NOTIFY changed)
  Q_PROPERTY(QRect crop READ crop NOTIFY changed)
  Q_PROPERTY(QRect view READ view NOTIFY changed)
  Q_PROPERTY(QRectF pendingCrop READ pendingCrop NOTIFY changed)
  Q_PROPERTY(QRectF textBox READ textBox NOTIFY changed)
  Q_PROPERTY(bool textBoxResizable READ textBoxResizable NOTIFY changed)
  Q_PROPERTY(int textInset READ textInset NOTIFY changed)
  Q_PROPERTY(bool editingCallout READ editingCallout NOTIFY changed)
  Q_PROPERTY(QFont annotationFont READ annotationFont NOTIFY changed)
  Q_PROPERTY(QString draftText READ draftText NOTIFY changed)
  Q_PROPERTY(bool editingText READ editingText NOTIFY changed)
  Q_PROPERTY(QRectF selectionBox READ selectionBox NOTIFY changed)
  Q_PROPERTY(QVariantList selectionEndpoints READ selectionEndpoints NOTIFY changed)
  Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY changed)
  Q_PROPERTY(QRectF selection READ selection NOTIFY changed)
  Q_PROPERTY(bool cropping READ cropping NOTIFY changed)
  Q_PROPERTY(bool drawingShape READ drawingShape NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
  Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)

 public:
  enum Tool { Select, Pen, Rectangle, Ellipse, Arrow, Text, Number, Blur, Line, AnnotationBox, ToolCount };
  Q_ENUM(Tool)

  using ToolDefaults = std::array<QVariantMap, ToolCount>;

  void reset(QImage image, const AnnotationDefaults& annotations = {}, const ToolDefaults& saved = {});
  QImage render(bool canvas = false) const;
  bool dirty() const { return state_.id != cleanStateId_; }
  quint64 stateId() const { return state_.id; }
  void markClean(quint64 id) { cleanStateId_ = id; }
  int revision() const { return revision_; }
  int tool() const { return tool_; }
  int propertyTool() const;
  QVariantMap properties() const;
  QRect crop() const { return state_.crop; }
  QRect view() const { return cropping() ? original_.rect() : crop(); }
  QRectF pendingCrop() const { return pendingCrop_.value_or(QRectF()); }
  bool hasSelection() const { return selected_ >= 0; }
  QRectF selection() const;
  QRectF selectionBox() const;
  QVariantList selectionEndpoints() const;
  QRectF textBox() const;
  bool textBoxResizable() const;
  int textInset() const;
  bool editingCallout() const { return textDraft_ && textDraft_->tool == AnnotationBox; }
  QFont annotationFont() const;
  QString draftText() const;
  bool editingText() const { return textDraft_.has_value(); }
  bool cropping() const { return pendingCrop_.has_value(); }
  bool drawingShape() const;
  bool busy() const { return gesture_.has_value() || cropping() || editingText(); }
  bool canUndo() const { return !busy() && !undo_.isEmpty(); }
  bool canRedo() const { return !busy() && !redo_.isEmpty(); }

  void setTool(int tool);
  Q_INVOKABLE void setPropertyValue(const QString& key, const QVariant& value);
  Q_INVOKABLE void setFontProperties(const QString& family, int weight, bool italic, int size);
  Q_INVOKABLE void begin(QPointF point, qreal tolerance);
  Q_INVOKABLE void beginTextResize(QPointF point, int edges);
  Q_INVOKABLE void beginAnnotationResize(QPointF point, int edges, int endpoint = -1);
  Q_INVOKABLE void move(QPointF point, bool constrainShape = false);
  Q_INVOKABLE void finish(QPointF point, bool constrainShape = false);
  Q_INVOKABLE void cancelGesture();
  Q_INVOKABLE void editSelectedText();
  Q_INVOKABLE bool editTextAt(QPointF point);
  Q_INVOKABLE void updateCalloutText(const QString& text);
  Q_INVOKABLE void commitText(const QString& text);
  Q_INVOKABLE void cancelText();
  Q_INVOKABLE void startCrop();
  Q_INVOKABLE void applyCrop();
  Q_INVOKABLE void cancelCrop();
  Q_INVOKABLE void deleteSelection();
  Q_INVOKABLE void undo();
  Q_INVOKABLE void redo();

 signals:
  void changed();
  void toolDefaultChanged(screenshot::EditorDocument::Tool tool, const QString& key, const QVariant& value);

 private:
  struct Mark {
    Tool tool = Select;
    QPolygonF points;
    QVariantMap style;
    int number = 0;
    // Callout points store the pinned tip and preferred label center.
    QRectF calloutBox;
    void placeCallout(const QRectF& crop, bool automatic = false);
    QPainterPath calloutLeader(QPainterPath* arrowhead = nullptr) const;
    void paintCallout(QPainter& painter, const QColorTransform& transform, bool chromeOnly) const;
    QRectF badgeBounds() const;
    QPainterPath highlightPath() const;
    QRectF bounds() const;
    QPainterPath path() const;
    bool hits(QPointF point, qreal tolerance) const;
    bool redacts() const { return tool == Blur && style.value("redact").toBool(); }
    void paint(QImage& image) const;
  };

  struct State {
    QList<Mark> marks;
    QRect crop;
    quint64 id = 0;
  };

  struct Gesture {
    State before;
    QPointF start;
    QRectF originalCrop;
    Qt::Edges edges;
    bool moveCrop = false;
    bool drawing = false;
    qreal tolerance = 0;
    bool resizingAnnotation = false;
    int endpoint = -1;
    std::optional<QRectF> originalTextBox = std::nullopt;
  };

  void notify();
  void remember(State previous);
  QPointF bounded(QPointF point) const;

  QImage original_;
  State state_;
  QList<State> undo_;
  QList<State> redo_;
  ToolDefaults defaults_;
  std::optional<Gesture> gesture_;
  std::optional<QRectF> pendingCrop_;
  std::optional<Mark> textDraft_;
  Tool tool_ = Select;
  qsizetype selected_ = -1;
  int revision_ = 0;
  quint64 nextStateId_ = 0;
  quint64 cleanStateId_ = 0;
};

}  // namespace screenshot
