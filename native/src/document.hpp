#pragma once
#include "ink.hpp"
#include <variant>
namespace mo {
class Document {
  struct Patch {
    int index;
    QRect rect;
    QImage pixels;
  };
  struct Step {
    QString name;
    quint64 id;
    std::variant<Stack, Patch> prior;
  };
  Stack content;
  QList<Step> steps;
  int cursor = 0;
  quint64 serial = 0, revision = 0, saved = 0;
  void record(Step step);
  void swapStep(int index);
  void commit(QString name, Stack updated);

public:
  explicit Document(Stack data, QString label)
      : content(std::move(data)), title(std::move(label)) {}
  QString title;
  Selection selection;
  double zoom = 0;
  QPointF offset;
  QImage image;
  const Stack &state() const { return content; }
  int position() const { return cursor; }
  bool dirty() const { return saved != revision; }
  void markSaved() { saved = revision; }
  QStringList labels() const;
  void jump(int target);
  void activate(int index);
  void add(Layer layer);
  void remove();
  void move(int to);
  void configure(QVariantMap props);
  void setText(Text value, bool create);
  void choose(QString shape, const QPolygonF &points);
  void crop(QRectF rect);
  void paint(QColor color, const QPolygonF &points = {}, double radius = 0,
             bool erase = false);
  void regenerate() { image = composite(content); }
};
Stack example();
} // namespace mo
