#include "surface.hpp"
#include <QCursor>
#include <QPainter>
#include <cmath>
Surface::Surface() : pattern(20, 20, QImage::Format_RGB32) {
  pattern.fill(QColor("#fcfcfc"));
  QPainter checker(&pattern);
  checker.fillRect(0, 0, 10, 10, QColor("#d6ddde"));
  checker.fillRect(10, 10, 10, 10, QColor("#d6ddde"));
  setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton);
  setAcceptHoverEvents(true);
  setAntialiasing(true);
  connect(this, &Surface::widthChanged, this, &Surface::viewChanged);
  connect(this, &Surface::heightChanged, this, &Surface::viewChanged);
  connect(this, &Surface::gridChanged, this, [this] { update(); });
}
void Surface::setEditor(Editor *value) {
  if (owner == value)
    return;
  if (owner)
    disconnect(owner, nullptr, this, nullptr);
  owner = value;
  if (owner) {
    connect(owner, &Editor::changed, this, [this] {
      reset();
      emit viewChanged();
    });
    connect(owner, &Editor::toolChanged, this, &Surface::reset);
    connect(owner, &Editor::radiusChanged, this, [this] { update(); });
  }
  reset();
  emit editorChanged();
  emit viewChanged();
}
double Surface::zoom() const {
  auto doc = owner ? owner->current() : nullptr;
  if (!doc)
    return 1;
  if (doc->zoom > 0)
    return doc->zoom;
  return std::clamp(std::min((width() - 56) / doc->image.width(),
                             (height() - 56) / doc->image.height()),
                    .01, 32.);
}
QPointF Surface::origin() const {
  auto doc = owner ? owner->current() : nullptr;
  if (!doc)
    return {};
  auto s = doc->image.size();
  return boundingRect().center() + doc->offset -
         QPointF(s.width(), s.height()) * (zoom() * .5);
}
QPointF Surface::positionInImage(QPointF p) const {
  return (p - origin()) / zoom();
}
void Surface::scaleTo(double scale) { zoomAt(scale, boundingRect().center()); }
void Surface::zoomAt(double scale, QPointF location) {
  if (!owner || !owner->current() || !std::isfinite(scale) || scale < 0)
    return;
  auto d = owner->current();
  auto before = positionInImage(location);
  d->zoom = scale == 0 ? 0 : std::clamp(scale, .01, 32.);
  if (scale == 0)
    d->offset = {};
  else
    d->offset += location - (origin() + before * d->zoom);
  emit viewChanged();
  update();
}
void Surface::wheelEvent(QWheelEvent *e) {
  auto delta = e->pixelDelta().isNull() ? e->angleDelta().y() / 120.
                                        : e->pixelDelta().y() / 36.;
  zoomAt(zoom() * std::pow(1.15, delta), e->position());
  e->accept();
}
void Surface::paint(QPainter *p) {
  if (!owner || !owner->current())
    return;
  auto doc = owner->current();
  double scale = zoom();
  auto bounds = QRectF(origin(), QSizeF(doc->image.size()) * scale);
  auto visible = boundingRect().intersected(bounds);
  if (visible.isEmpty())
    return;
  p->fillRect(bounds.adjusted(-2, -1, 2, 3).intersected(boundingRect()),
              QColor(0, 0, 0, 30));
  p->fillRect(visible, QBrush(pattern));
  p->setRenderHint(QPainter::SmoothPixmapTransform, scale < 1);
  // Restrict source coordinates to the visible area even at 3200%.
  QRectF source(positionInImage(visible.topLeft()), visible.size() / scale);
  p->drawImage(visible, doc->image, source);
  p->setClipRect(visible);
  if (pixelGrid && scale >= 10) {
    p->setPen(QPen(QColor(64, 64, 64, 65), 1));
    for (double x = std::ceil(source.left()); x <= source.right(); x++)
      p->drawLine(QLineF(bounds.left() + x * scale, visible.top(),
                         bounds.left() + x * scale, visible.bottom()));
    for (double y = std::ceil(source.top()); y <= source.bottom(); y++)
      p->drawLine(QLineF(visible.left(), bounds.top() + y * scale,
                         visible.right(), bounds.top() + y * scale));
  }
  p->setRenderHint(QPainter::Antialiasing, true);
  QTransform transform;
  transform.translate(bounds.left(), bounds.top());
  transform.scale(scale, scale);
  auto outline = [&](const QPainterPath &shape) {
    auto screen = transform.map(shape);
    p->setPen(QPen(Qt::white, 1.5));
    p->drawPath(screen);
    p->setPen(QPen(QColor("#162928"), 1.2, Qt::DashLine));
    p->drawPath(screen);
  };
  if (!doc->selection.empty())
    outline(doc->selection.outline);
  if (!path.isEmpty()) {
    if (action == "brush" || action == "eraser") {
      auto ink = action == "eraser" ? QColor(244, 244, 244, 155) : owner->color;
      p->setPen(QPen(ink, owner->radius * scale * 2, Qt::SolidLine,
                     Qt::RoundCap, Qt::RoundJoin));
      auto points = transform.map(path);
      if (points.size() == 1)
        p->drawPoint(points.first());
      else
        p->drawPolyline(points);
    } else {
      QPainterPath shape;
      if (action == "ellipse")
        shape.addEllipse(path.boundingRect());
      else if (action == "lasso") {
        shape.addPolygon(path);
        shape.closeSubpath();
      } else if (action == "rect" || action == "crop")
        shape.addRect(path.boundingRect());
      if (action == "crop") {
        QPainterPath shade;
        shade.addRect(visible);
        shade.addPath(transform.map(shape));
        p->fillPath(shade, QColor(0, 0, 0, 115));
      }
      outline(shape);
    }
  }
  if (inside && (owner->tool == "brush" || owner->tool == "eraser")) {
    auto radius = owner->radius * scale;
    p->setPen(QPen(Qt::black, 2));
    p->drawEllipse(mouse, radius, radius);
    p->setPen(QPen(Qt::white, 1));
    p->drawEllipse(mouse, radius, radius);
  }
}
void Surface::pointer(QPointF pos) {
  inside = true;
  mouse = pos;
  if (!owner || !owner->current())
    return;
  auto q = positionInImage(pos);
  owner->inspect({int(std::floor(q.x())), int(std::floor(q.y()))},
                 action == "eyedropper");
  if (owner->tool == "brush" || owner->tool == "eraser")
    update();
}
void Surface::hoverMoveEvent(QHoverEvent *e) { pointer(e->position()); }
void Surface::hoverLeaveEvent(QHoverEvent *) {
  inside = false;
  if (owner)
    owner->inspect({-1, -1}, false);
  update();
}
void Surface::reset() {
  action.clear();
  path.clear();
  setCursor(space || (owner && owner->tool == "hand") ? Qt::OpenHandCursor
                                                      : Qt::CrossCursor);
  update();
}
void Surface::mousePressEvent(QMouseEvent *e) {
  forceActiveFocus();
  if (!owner || !owner->current() || owner->busy())
    return;
  action = space || e->button() == Qt::MiddleButton ? "hand" : owner->tool;
  last = e->position();
  if (action == "hand")
    setCursor(Qt::ClosedHandCursor);
  else if (action != "eyedropper")
    path << positionInImage(last);
  pointer(last);
  update();
}
void Surface::mouseMoveEvent(QMouseEvent *e) {
  if (!owner || !owner->current() || action.isEmpty())
    return;
  auto pos = e->position();
  if (action == "hand")
    owner->current()->offset += pos - last;
  else if (!path.isEmpty()) {
    if (action == "rect" || action == "ellipse" || action == "crop")
      path.resize(1);
    auto next = positionInImage(pos);
    if (next != path.last() && path.size() < 65536)
      path << next;
  }
  last = pos;
  pointer(pos);
  update();
}
void Surface::mouseReleaseEvent(QMouseEvent *e) {
  if (e->position() != last)
    mouseMoveEvent(e);
  auto line = path;
  auto op = action;
  reset();
  if (!line.isEmpty() && owner) {
    if ((op == "rect" || op == "ellipse" || op == "lasso") &&
        line.boundingRect().isEmpty())
      owner->action("none");
    else
      owner->gesture(op, line);
  }
}
void Surface::mouseUngrabEvent() { reset(); }
void Surface::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Space) {
    if (!e->isAutoRepeat()) {
      space = true;
      reset();
    }
    return;
  }
  if (e->key() == Qt::Key_Escape) {
    reset();
    return;
  }
  QQuickPaintedItem::keyPressEvent(e);
}
void Surface::keyReleaseEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Space) {
    if (!e->isAutoRepeat()) {
      space = false;
      reset();
    }
    return;
  }
  QQuickPaintedItem::keyReleaseEvent(e);
}
void Surface::focusOutEvent(QFocusEvent *e) {
  space = false;
  reset();
  QQuickPaintedItem::focusOutEvent(e);
}
