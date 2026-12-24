#include "ink.hpp"
#include <QBuffer>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <cmath>
#include <fang/files.hpp>
namespace mo {
void checkSize(QSize size) {
  require(size.isValid() && !size.isEmpty() && size.width() <= MaxSide &&
              size.height() <= MaxSide &&
              qint64(size.width()) * size.height() <= MaxArea,
          "图像尺寸超限，单边应在 1 至 16384 像素内，面积不超过 67108864 像素");
}
QImage blank(QSize size, QColor color) {
  checkSize(size);
  QImage image(size, Format);
  require(!image.isNull(), "内存不足，无法创建图像");
  image.fill(color);
  return image;
}
Stack create(QSize size, QColor color) {
  Layer base;
  base.name = "背景";
  base.pixels = blank(size, color);
  return {size, {base}, 0, {}};
}
Stack load(QUrl source) {
  auto data = fang::read(source, {"png", "jpg", "jpeg"}, 256LL << 20);
  QBuffer buffer(&data);
  buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);
  reader.setDecideFormatFromContent(true);
  auto codec = reader.format();
  require(codec == "png" || codec == "jpeg" || codec == "jpg",
          "无法识别 PNG 或 JPEG 图像");
  checkSize(reader.size());
  auto image = reader.read();
  require(!image.isNull(), "读取失败 · " + reader.errorString());
  checkSize(image.size());
  auto space = image.colorSpace();
  // Preserve RGB profiles. Other models require an actual conversion for RGBA
  // editing.
  if (space.isValid() && space.colorModel() != QColorSpace::ColorModel::Rgb) {
    image = image.convertedToColorSpace(QColorSpace::SRgb, Format);
    space = QColorSpace::SRgb;
  }
  Layer base;
  base.name = "背景";
  base.pixels = image.convertToFormat(Format);
  require(!base.pixels.isNull(), "图像转换失败");
  base.pixels.setDevicePixelRatio(1);
  return {base.pixels.size(), {base}, 0, space};
}
void save(const QImage &pixels, QUrl target, int quality) {
  require(!pixels.isNull(), "没有可保存的像素");
  bool png = QFileInfo(fang::localPath(target, {"png", "jpg", "jpeg"}))
                 .suffix()
                 .toLower() == "png";
  auto output = png ? pixels : pixels.convertToFormat(QImage::Format_RGB888);
  QByteArray bytes;
  QBuffer device(&bytes);
  require(device.open(QIODevice::WriteOnly), "无法创建输出缓冲");
  QImageWriter writer(&device, png ? "png" : "jpeg");
  if (!png)
    writer.setQuality(std::clamp(quality, 1, 100));
  if (!writer.write(output))
    throw std::runtime_error(writer.errorString().toStdString());
  device.close();
  QImage check = QImage::fromData(bytes, png ? "PNG" : "JPEG");
  require(!check.isNull() && check.size() == pixels.size(),
          "导出校验失败，未写入文件");
  fang::save(target, {"png", "jpg", "jpeg"}, bytes);
}
void drawText(Layer &layer, QSize size) {
  auto &t = layer.text;
  require(t.value.size() <= 65536 && t.size >= 4 && t.size <= 512 &&
              t.color.isValid() && std::isfinite(t.origin.x()) &&
              std::isfinite(t.origin.y()),
          "文字参数无效，字号应为 4 至 512 像素");
  auto image = blank(size);
  QPainter p(&image);
  p.setRenderHint(QPainter::TextAntialiasing);
  QFont font(t.family);
  font.setPixelSize(t.size);
  p.setFont(font);
  p.setPen(t.color);
  auto baseline = t.origin + QPointF(0, QFontMetricsF(font).ascent());
  for (auto line : t.value.split('\n')) {
    p.drawText(baseline, line.remove('\r').replace('\t', "    "));
    baseline.ry() += t.size * 1.25;
  }
  p.end();
  layer.pixels = std::move(image);
  layer.name =
      t.value.trimmed().isEmpty() ? "文字" : t.value.simplified().left(48);
}
namespace {
uchar channel(float value) {
  return uchar(std::clamp(value, 0.f, 255.f) + .5f);
}
uchar unit(float f) { return channel(f * 255.f); }
float blend(float b, float s, Mode mode) {
  switch (mode) {
  case Mode::Multiply:
    return b * s;
  case Mode::Screen:
    return b + s - b * s;
  case Mode::Overlay:
    return b <= .5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
  default:
    return s;
  }
}
} // namespace
void over(uchar *dst, const uchar *source, float opacity, Mode mode) {
  const auto alpha = source[3] / 255.f * opacity;
  if (alpha <= 0)
    return;
  if (mode == Mode::Normal && alpha >= 1) {
    std::copy_n(source, 4, dst);
    return;
  }
  auto back = dst[3] / 255.f, out = alpha + back * (1 - alpha);
  for (int i = 0; i < 3; i++) {
    float b = dst[i] / 255.f, s = source[i] / 255.f;
    auto co = alpha * (1 - back) * s + alpha * back * blend(b, s, mode) +
              (1 - alpha) * back * b;
    dst[i] = unit(co / out);
  }
  dst[3] = unit(out);
}
std::array<float, 256> curveLut(Curve points) {
  require(points.size() >= 2 && points.size() <= 16,
          "曲线需要 2 至 16 个控制点");
  for (auto &p : points) {
    require(std::isfinite(p.x()) && std::isfinite(p.y()),
            "曲线坐标必须为有限值");
    p.setX(std::clamp(p.x(), 0., 255.));
    p.setY(std::clamp(p.y(), 0., 255.));
  }
  std::sort(points.begin(), points.end(),
            [](auto a, auto b) { return a.x() < b.x(); });
  int n = points.size() - 1;
  std::array<float, 16> slopes{}, tangents{};
  for (int i = 0; i < n; i++) {
    float dx = float(points[i + 1].x()) - float(points[i].x());
    require(dx >= std::numeric_limits<float>::epsilon(),
            "曲线控制点的横坐标不能重复");
    slopes[i] = (float(points[i + 1].y()) - float(points[i].y())) / dx;
  }
  tangents[0] = slopes[0];
  tangents[n] = slopes[n - 1];
  for (int i = 1; i < n; i++) {
    auto a = slopes[i - 1], b = slopes[i];
    tangents[i] = a * b <= 0 ? 0.f : 3.f * (a * b) / (a + b);
  }
  std::array<float, 256> table;
  int k = 0;
  for (int i = 0; i < 256; i++) {
    while (k < n - 1 && i > points[k + 1].x())
      ++k;
    float x = points[k].x(), dx = float(points[k + 1].x()) - x;
    float t = std::clamp((i - x) / dx, 0.f, 1.f);
    float h0 = 2 * t * t * t - 3 * t * t + 1, h1 = t * t * t - 2 * t * t + t,
          h2 = -2 * t * t * t + 3 * t * t, h3 = t * t * t - t * t;
    float y = h0 * float(points[k].y()) + h1 * dx * tangents[k] +
              h2 * float(points[k + 1].y()) + h3 * dx * tangents[k + 1];
    table[i] = std::clamp(y, 0.f, 255.f);
  }
  return table;
}
namespace {
void hue(uchar *pixel, float angle, float amount) {
  float r = pixel[0] / 255.f, g = pixel[1] / 255.f, b = pixel[2] / 255.f;
  float mx = std::max({r, g, b}), mn = std::min({r, g, b});
  if (mx == mn)
    return;
  float l = (mx + mn) / 2, d = mx - mn,
        s = l <= .5f ? d / (mx + mn) : d / (2 - mx - mn);
  float h = mx == r   ? 60.f * std::fmod((g - b) / d, 6.f)
            : mx == g ? 60.f * ((b - r) / d + 2)
                      : 60.f * ((r - g) / d + 4);
  if (h < 0)
    h += 360;
  h = std::fmod(h + angle, 360.f);
  if (h < 0)
    h += 360;
  float c = (1 - std::abs(2 * l - 1)) * s, hp = h / 60.f,
        x = c * (1 - std::abs(std::fmod(hp, 2.f) - 1)), m = l - c / 2;
  const float palette[][3] = {{c, x, 0}, {x, c, 0}, {0, c, x},
                              {0, x, c}, {x, 0, c}, {c, 0, x}};
  auto src = palette[std::min(5, int(hp))];
  for (int i = 0; i < 3; i++)
    pixel[i] = channel(pixel[i] + (unit(src[i] + m) - pixel[i]) * amount);
}
} // namespace
QImage composite(const Stack &state) {
  auto result = blank(state.size);
  result.setColorSpace(state.space);
  for (auto &l : state.layers) {
    if (!l.visible || l.opacity <= 0)
      continue;
    if (l.kind == Kind::Raster || l.kind == Kind::Text) {
      require(l.pixels.size() == state.size && l.pixels.format() == Format,
              "图层像素尺寸或格式无效");
      for (int y = 0; y < result.height(); y++) {
        auto *dst = result.scanLine(y);
        auto *src = l.pixels.constScanLine(y);
        for (int x = 0; x < result.width(); x++)
          over(dst + 4 * x, src + 4 * x, l.opacity, l.mode);
      }
    } else {
      std::array<uchar, 256> lut;
      if (l.kind != Kind::Hue) {
        auto table = l.kind == Kind::Curves ? curveLut(l.curve)
                                            : std::array<float, 256>{};
        for (int i = 0; i < 256; i++) {
          float value =
              l.kind == Kind::Curves ? table[i] : i + l.amount * 255.f;
          lut[i] = channel(i + (value - i) * l.opacity);
        }
      }
      for (int y = 0; y < result.height(); y++) {
        auto *p = result.scanLine(y);
        for (int x = 0; x < result.width(); x++, p += 4) {
          if (l.kind == Kind::Hue)
            hue(p, l.amount, l.opacity);
          else
            for (int i = 0; i < 3; i++)
              p[i] = lut[p[i]];
        }
      }
    }
  }
  return result;
}
} // namespace mo
