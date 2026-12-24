#pragma once
#include "editor.hpp"
#include <QPointer>
#include <QQuickPaintedItem>
class Surface : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(Editor *editor READ editor WRITE setEditor NOTIFY editorChanged)
  Q_PROPERTY(double zoom READ zoom NOTIFY viewChanged)
  Q_PROPERTY(bool pixelGrid MEMBER pixelGrid NOTIFY gridChanged)
  QPointer<Editor> owner;
  bool pixelGrid = true;
  QString action;
  QPolygonF path;
  QPointF last, mouse;
  bool space = false, inside = false;
  QImage pattern;
  QPointF origin() const;
  void zoomAt(double scale, QPointF location);
  void pointer(QPointF position);
  void reset();

public:
  Surface();
  Editor *editor() const { return owner; }
  void setEditor(Editor *);
  void paint(QPainter *p) override;
  double zoom() const;
  QPointF positionInImage(QPointF point) const;
  Q_INVOKABLE void scaleTo(double scale);
signals:
  void editorChanged();
  void viewChanged();
  void gridChanged();

protected:
  void hoverMoveEvent(QHoverEvent *) override;
  void hoverLeaveEvent(QHoverEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseUngrabEvent() override;
  void keyPressEvent(QKeyEvent *) override;
  void keyReleaseEvent(QKeyEvent *) override;
  void focusOutEvent(QFocusEvent *) override;
};
