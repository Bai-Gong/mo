#include "ink.hpp"
#include <cmath>
namespace mo {
namespace {
uchar maskValue(double f) { return uchar(std::clamp(f, 0., 1.) * 255. + .5); }
QRect clipped(QRectF r, QSize size) {
  return r.intersected(QRectF(QPointF(0, 0), size))
      .toAlignedRect()
      .intersected(QRect({}, size));
}
double overlap(int x, double left, double right) {
  return std::max(0., std::min(x + 1., right) - std::max(double(x), left));
}
void validate(const QPolygonF &points) {
  require(points.size() <= 65536, "路径点过多");
  for (auto p : points)
    require(std::isfinite(p.x()) && std::isfinite(p.y()) &&
                std::abs(p.x()) <= 1e8 && std::abs(p.y()) <= 1e8,
            "路径坐标无效");
}
} // namespace
Selection select(QSize size, QString kind, const QPolygonF &points) {
  checkSize(size);
  validate(points);
  Selection result;
  result.mask = QImage(size, QImage::Format_Grayscale8);
  require(!result.mask.isNull(), "无法创建选区蒙版");
  result.mask.fill(0);
  auto bounds = points.boundingRect();
  auto clip = clipped(bounds, size);
  if (kind == "rect") {
    result.outline.addRect(bounds);
    for (int y = clip.top(); y <= clip.bottom(); y++) {
      double dy = overlap(y, bounds.top(), bounds.bottom());
      auto line = result.mask.scanLine(y);
      for (int x = clip.left(); x <= clip.right(); x++)
        line[x] = maskValue(dy * overlap(x, bounds.left(), bounds.right()));
    }
  } else if (kind == "ellipse") {
    result.outline.addEllipse(bounds);
    auto center = bounds.center();
    double rx = bounds.width() / 2, ry = bounds.height() / 2;
    if (rx <= 0 || ry <= 0)
      return result;
    for (int y = clip.top(); y <= clip.bottom(); y++) {
      auto line = result.mask.scanLine(y);
      for (int x = clip.left(); x <= clip.right(); x++) {
        int hits = 0;
        for (int j = 0; j < 4; j++)
          for (int i = 0; i < 4; i++) {
            auto dx = (x + (i + .5) / 4 - center.x()) / rx,
                 dy = (y + (j + .5) / 4 - center.y()) / ry;
            if (dx * dx + dy * dy <= 1)
              hits++;
          }
        line[x] = maskValue(hits / 16.);
      }
    }
  } else {
    require(kind == "lasso", "未知选择工具");
    if (points.size() < 3)
      return result;
    result.outline.addPolygon(points);
    result.outline.closeSubpath();
    // Sort each scanline's crossings once. Odd-even winding also handles
    // self-intersections.
    QList<double> crosses;
    for (int y = clip.top(); y <= clip.bottom(); y++) {
      auto line = result.mask.scanLine(y);
      for (int sy = 0; sy < 4; sy++) {
        double py = y + (sy + .5) / 4;
        crosses.clear();
        QPointF prev = points.last();
        for (auto v : points) {
          if ((prev.y() > py) != (v.y() > py))
            crosses.append(
                (prev.x() - v.x()) * (py - v.y()) / (prev.y() - v.y()) + v.x());
          prev = v;
        }
        std::sort(crosses.begin(), crosses.end());
        for (int i = 1; i < crosses.size(); i += 2) {
          int start = int(std::clamp(std::ceil(crosses[i - 1] * 4 - .5), 0.,
                                     size.width() * 4.));
          int end = int(std::clamp(std::ceil(crosses[i] * 4 - .5), 0.,
                                   size.width() * 4.));
          for (int x = start; x < end; x++)
            ++line[x / 4];
        }
      }
      for (int x = clip.left(); x <= clip.right(); x++)
        line[x] = maskValue(line[x] / 16.);
    }
  }
  return result;
}
bool apply(QImage &pixels, const Selection &selection, QColor color,
           const QPolygonF &stroke, double radius, bool erase) {
  require(pixels.format() == Format &&
              (selection.empty() || selection.mask.size() == pixels.size()),
          "无效的像素或选区");
  validate(stroke);
  require(std::isfinite(radius) && color.isValid(), "画笔参数无效");
  QRect area = pixels.rect();
  QList<float> coverage;
  if (!stroke.empty()) {
    radius = std::clamp(radius, .5, 512.);
    auto margin = radius + 1;
    auto dirty = [&](QRectF r) {
      return clipped(r.adjusted(-margin, -margin, margin, margin),
                     pixels.size());
    };
    area = dirty(stroke.boundingRect());
    if (area.isEmpty())
      return false;
    coverage.resize(area.width() * area.height());
    auto prev = stroke.first();
    for (auto v : stroke) {
      auto segment = dirty(QRectF(prev, v).normalized());
      auto delta = v - prev;
      double length = QPointF::dotProduct(delta, delta);
      for (int y = segment.top(); y <= segment.bottom(); y++) {
        int offset = (y - area.top()) * area.width() - area.left();
        for (int x = segment.left(); x <= segment.right(); x++) {
          auto center = QPointF(x + .5, y + .5);
          double t =
              length <= 0
                  ? 0.
                  : std::clamp(QPointF::dotProduct(center - prev, delta) /
                                   length,
                               0., 1.);
          auto dist = center - (prev + t * delta);
          float amount = std::clamp(
              radius + .5 - std::sqrt(QPointF::dotProduct(dist, dist)), 0., 1.);
          coverage[offset + x] = std::max(coverage[offset + x], amount);
        }
      }
      prev = v;
    }
  } else if (erase || radius != 0)
    return false;
  bool touched = false;
  const uchar rgba[] = {uchar(color.red()), uchar(color.green()),
                        uchar(color.blue()), uchar(color.alpha())};
  for (int y = area.top(); y <= area.bottom(); y++) {
    auto line = pixels.scanLine(y);
    for (int x = area.left(); x <= area.right(); x++) {
      auto amount = selection.coverage(x, y);
      if (!coverage.empty())
        amount *= coverage[(y - area.top()) * area.width() + x - area.left()];
      if (amount <= 0)
        continue;
      auto *p = line + 4 * x;
      std::array<uchar, 4> previous = {p[0], p[1], p[2], p[3]};
      if (erase) {
        p[3] = uchar(p[3] / 255.f * (1 - amount) * 255.f + .5f);
        if (!p[3])
          p[0] = p[1] = p[2] = 0;
      } else {
        auto alpha = amount * (rgba[3] / 255.f), background = p[3] / 255.f;
        if (alpha <= 0)
          continue;
        float out = alpha + background * (1 - alpha);
        for (int c = 0; c < 3; c++) {
          auto result = (alpha * (rgba[c] / 255.f) +
                         (1 - alpha) * background * (p[c] / 255.f)) /
                        out;
          p[c] = uchar(std::clamp(result, 0.f, 1.f) * 255.f + .5f);
        }
        p[3] = uchar(std::clamp(out, 0.f, 1.f) * 255.f + .5f);
      }
      touched |= !std::equal(previous.begin(), previous.end(), p);
    }
  }
  return touched;
}
} // namespace mo
