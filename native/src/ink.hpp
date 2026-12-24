#pragma once
#include <QColorSpace>
#include <QImage>
#include <QPainterPath>
#include <QUrl>
#include <QVariantMap>
#include <array>
#include <stdexcept>
namespace mo {
constexpr int MaxSide = 16384;
constexpr qint64 MaxArea = 67108864;
constexpr auto Format = QImage::Format_RGBA8888;
inline void require(bool test, const QString &error) {
  if (!test)
    throw std::runtime_error(error.toStdString());
}
enum class Mode { Normal, Multiply, Screen, Overlay };
enum class Kind { Raster, Text, Brightness, Curves, Hue };
struct Text {
  QString value, family;
  int size = 48;
  QColor color = Qt::black;
  QPointF origin;
  bool operator==(const Text &) const = default;
};
using Curve = QList<QPointF>;
struct Layer {
  QString name;
  Kind kind = Kind::Raster;
  Mode mode = Mode::Normal;
  bool visible = true;
  float opacity = 1;
  QImage pixels;
  Text text;
  float amount = 0;
  Curve curve{{0, 0}, {255, 255}};
};
struct Stack {
  QSize size;
  QList<Layer> layers;
  int active = 0;
  QColorSpace space;
  Layer &current() { return layers[active]; }
  const Layer &current() const { return layers[active]; }
};
QImage blank(QSize size, QColor color = Qt::transparent);
void checkSize(QSize size);
Stack create(QSize size, QColor color);
Stack load(QUrl source);
void save(const QImage &pixels, QUrl target, int quality);
void drawText(Layer &layer, QSize size);
std::array<float, 256> curveLut(Curve points);
QImage composite(const Stack &state);
struct Selection {
  QImage mask;
  QPainterPath outline;
  bool empty() const { return mask.isNull(); }
  float coverage(int x, int y) const {
    return empty() ? 1.f : mask.constScanLine(y)[x] / 255.f;
  }
};
Selection select(QSize size, QString kind, const QPolygonF &points);
bool apply(QImage &pixels, const Selection &selection, QColor color,
           const QPolygonF &stroke = {}, double radius = 0, bool erase = false);
void over(uchar *dst, const uchar *source, float opacity, Mode mode);
} // namespace mo
