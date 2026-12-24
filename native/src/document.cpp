#include "document.hpp"
#include <QFont>
#include <QGuiApplication>
#include <QSet>
#include <cmath>
namespace mo {
namespace {
qint64 usage(const Stack &stack, QSet<qint64> &seen) {
  qint64 bytes = 0;
  for (auto &layer : stack.layers) {
    auto key = layer.pixels.cacheKey();
    if (!seen.contains(key)) {
      seen.insert(key);
      bytes += layer.pixels.sizeInBytes();
    }
  }
  return bytes;
}
void check(const Stack &stack) {
  QSet<qint64> seen;
  require(stack.layers.size() <= 512 &&
              usage(stack, seen) <= 1024LL * 1024 * 1024,
          "图层内存超过预览版上限，请减小画布或减少图层");
}
} // namespace
QStringList Document::labels() const {
  QStringList result{serial > steps.size() ? "较早的状态" : "初始状态"};
  for (auto &step : steps)
    result.append(step.name);
  return result;
}
void Document::record(Step step) {
  while (steps.size() > cursor)
    steps.removeLast();
  steps.append(std::move(step));
  revision = ++serial;
  QSet<qint64> seen;
  usage(content, seen);
  qint64 bytes = 0;
  // Keep up to 50 actions. Count each shared image only once.
  for (int i = steps.size() - 1; i >= 0; i--) {
    auto &prior = steps.at(i).prior;
    if (auto old = std::get_if<Stack>(&prior))
      bytes += usage(*old, seen);
    else
      bytes += std::get<Patch>(prior).pixels.sizeInBytes();
    if (steps.size() - i > 50 ||
        (bytes > (512LL << 20) && i < steps.size() - 1)) {
      steps.remove(0, i + 1);
      break;
    }
  }
  cursor = steps.size();
}
void Document::commit(QString name, Stack updated) {
  check(updated);
  Step previous{std::move(name), revision, std::move(content)};
  content = std::move(updated);
  record(std::move(previous));
}
void Document::swapStep(int index) {
  auto &step = steps[index];
  if (auto stack = std::get_if<Stack>(&step.prior)) {
    if (stack->size != content.size)
      selection = {};
    std::swap(*stack, content);
  } else {
    auto &patch = std::get<Patch>(step.prior);
    content.active = patch.index;
    auto &image = content.current().pixels;
    for (int row = 0; row < patch.rect.height(); row++) {
      auto *dst =
          image.scanLine(row + patch.rect.top()) + 4 * patch.rect.left();
      auto *src = patch.pixels.scanLine(row);
      std::swap_ranges(src, src + 4 * patch.rect.width(), dst);
    }
  }
  std::swap(revision, step.id);
}
void Document::jump(int target) {
  target = std::clamp(target, 0, int(steps.size()));
  while (cursor > target)
    swapStep(--cursor);
  while (cursor < target)
    swapStep(cursor++);
}
void Document::activate(int index) {
  require(index >= 0 && index < content.layers.size(), "请选择图层");
  content.active = index;
}
void Document::add(Layer layer) {
  if (layer.kind == Kind::Raster && layer.pixels.isNull())
    layer.pixels = blank(content.size);
  if (layer.kind == Kind::Text)
    drawText(layer, content.size);
  if (layer.kind == Kind::Curves)
    curveLut(layer.curve);
  auto next = content;
  next.layers.append(layer);
  next.active = next.layers.size() - 1;
  commit("新增 · " + layer.name, next);
}
void Document::remove() {
  require(content.layers.size() > 1, "文档至少要保留一个图层");
  auto next = content;
  next.layers.removeAt(next.active);
  next.active = std::min(next.active, int(next.layers.size()) - 1);
  commit("删除图层", next);
}
void Document::move(int to) {
  require(to >= 0 && to < content.layers.size(), "目标图层位置无效");
  if (to == content.active)
    return;
  auto next = content;
  next.layers.move(next.active, to);
  next.active = to;
  commit("移动图层", next);
}
void Document::configure(QVariantMap props) {
  auto next = content;
  auto &layer = next.current();
  auto prior = content.current();
  auto numeric = [&](QString key, float minimum, float maximum) {
    bool ok;
    double value = props[key].toDouble(&ok);
    require(ok && std::isfinite(value), "图层数值无效");
    return std::clamp(float(value), minimum, maximum);
  };
  if (props.contains("name")) {
    auto name = props["name"].toString().trimmed();
    require(!name.isEmpty(), "图层名不能为空");
    layer.name = name;
  }
  if (props.contains("visible"))
    layer.visible = props["visible"].toBool();
  if (props.contains("opacity"))
    layer.opacity = numeric("opacity", 0, 1);
  if (props.contains("mode"))
    layer.mode = Mode(int(numeric("mode", 0, 3)));
  if (props.contains("amount")) {
    auto max = layer.kind == Kind::Hue ? 360.f : 1.f;
    layer.amount = numeric("amount", -max, max);
  }
  if (props.contains("curve")) {
    Curve points;
    for (auto p : props["curve"].toList()) {
      auto xy = p.toList();
      bool okX, okY;
      auto x = xy.value(0).toDouble(&okX), y = xy.value(1).toDouble(&okY);
      require(okX && okY && std::isfinite(x) && std::isfinite(y),
              "曲线控制点无效");
      points.append({std::clamp(x, 0., 255.), std::clamp(y, 0., 255.)});
    }
    curveLut(points);
    std::sort(points.begin(), points.end(),
              [](auto a, auto b) { return a.x() < b.x(); });
    layer.curve = points;
  }
  if (prior.name == layer.name && prior.visible == layer.visible &&
      prior.opacity == layer.opacity && prior.mode == layer.mode &&
      prior.amount == layer.amount && prior.curve == layer.curve)
    return;
  commit("图层属性 · " + layer.name, next);
}
void Document::setText(Text t, bool create) {
  if (create) {
    Layer layer;
    layer.kind = Kind::Text;
    layer.text = t;
    add(layer);
    return;
  }
  require(content.current().kind == Kind::Text, "请选择文字图层");
  if (content.current().text == t)
    return;
  auto next = content;
  next.current().text = t;
  drawText(next.current(), next.size);
  commit("编辑文字", next);
}
void Document::choose(QString shape, const QPolygonF &points) {
  if (shape == "none")
    selection = {};
  else if (shape == "all")
    selection =
        select(content.size, "rect",
               {{0, 0},
                {double(content.size.width()), double(content.size.height())}});
  else
    selection = select(content.size, shape, points);
}
void Document::crop(QRectF rect) {
  rect = rect.normalized().intersected(QRectF(QPointF(), content.size));
  int x = qRound(rect.left()), y = qRound(rect.top());
  QRect area(x, y, qRound(rect.right()) - x, qRound(rect.bottom()) - y);
  require(!area.isEmpty(), "裁剪至少保留一个像素");
  if (area.size() == content.size)
    return;
  auto next = content;
  for (auto &l : next.layers) {
    if (l.kind == Kind::Text)
      l.text.origin -= area.topLeft();
    if (!l.pixels.isNull()) {
      auto cropped = l.pixels.copy(area);
      require(!cropped.isNull(), "裁剪失败，内存不足");
      l.pixels = cropped;
    }
  }
  next.size = area.size();
  commit("裁剪", next);
  selection = {};
}
void Document::paint(QColor color, const QPolygonF &points, double radius,
                     bool erase) {
  auto &layer = content.current();
  require(layer.kind == Kind::Raster, "只能在像素图层上绘制和填充");
  QRect region({}, content.size);
  if (points.empty()) {
    if (radius != 0 || erase)
      return;
    if (!selection.empty())
      region =
          region.intersected(selection.outline.boundingRect().toAlignedRect());
  } else {
    require(std::isfinite(radius), "笔刷尺寸无效");
    auto r = std::clamp(radius, .5, 512.) + 1;
    region = region.intersected(
        points.boundingRect().adjusted(-r, -r, r, r).toAlignedRect());
  }
  if (region.isEmpty())
    return;
  auto prior = layer.pixels.copy(region);
  require(!prior.isNull(), "内存不足，无法记录绘制历史");
  if (!apply(layer.pixels, selection, color, points, radius, erase))
    return;
  record({points.empty() ? "填充"
          : erase        ? "橡皮"
                         : "画笔",
          revision, Patch{content.active, region, prior}});
}
// Editable version of the original M4 acceptance scene. The Qt font engine
// uses the system CJK fallback. Fit its named layers to the original canvas.
Stack example() {
  QSize size(480, 320);
  auto stack = create(size, {16, 24, 48});
  auto fill = [&](QString name, QString tool, QPolygonF points, QColor color) {
    Layer l;
    l.name = name;
    l.pixels = blank(size);
    apply(l.pixels, select(size, tool, points), color);
    stack.layers.append(l);
  };
  fill("天空", "rect", {{0, 0}, {480, 210}}, {100, 149, 237});
  fill("地面", "rect", {{0, 210}, {480, 320}}, {24, 72, 36});
  fill("太阳", "ellipse", {{328, 24}, {408, 104}}, {255, 215, 0});
  Layer brightness;
  brightness.kind = Kind::Brightness;
  brightness.name = "亮度";
  brightness.amount = .12;
  Layer curves;
  curves.kind = Kind::Curves;
  curves.name = "曲线";
  curves.curve = {{0, 0}, {96, 64}, {160, 208}, {255, 255}};
  Layer hue;
  hue.kind = Kind::Hue;
  hue.name = "色相";
  hue.amount = 18;
  stack.layers << brightness << curves << hue;
  Layer title;
  title.kind = Kind::Text;
  title.text = {
      "百工·墨", QGuiApplication::font().family(), 56, Qt::white, {142, 150}};
  Layer subtitle;
  subtitle.kind = Kind::Text;
  subtitle.text = {"图层 · 调色 · 文字，非破坏编辑",
                   title.text.family,
                   20,
                   {228, 236, 255},
                   {106, 227}};
  drawText(title, size);
  drawText(subtitle, size);
  stack.layers << title << subtitle;
  stack.active = stack.layers.size() - 2;
  return stack;
}
} // namespace mo
