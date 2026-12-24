#include "editor.hpp"
#include <QFontDatabase>
#include <QtConcurrentRun>
#include <cmath>
using namespace mo;
Editor::Editor() {
  auto doc = std::make_shared<Document>(example(), "示例 · 分层宣传图");
  doc->regenerate();
  append(doc);
}
QStringList Editor::fonts() const { return QFontDatabase::families(); }
bool Editor::modified() const {
  return std::any_of(docs.cbegin(), docs.cend(),
                     [](const Doc &d) { return d->dirty(); });
}
QVariantList Editor::tabs() const {
  QVariantList result;
  for (auto &d : docs)
    result << QVariantMap{{"title", d->title}, {"dirty", d->dirty()}};
  return result;
}
QVariantMap Editor::info() const {
  auto doc = current();
  if (!doc)
    return {};
  auto &s = doc->state();
  auto &layer = s.current();
  QVariantList list, curve;
  for (int i = int(s.layers.size()) - 1; i >= 0; --i) {
    auto &l = s.layers[i];
    list << QVariantMap{{"key", i},
                        {"name", l.name},
                        {"visible", l.visible},
                        {"kind", int(l.kind)}};
  }
  for (auto point : layer.curve)
    curve.append(QVariant(QVariantList{point.x(), point.y()}));
  auto &t = layer.text;
  return {{"title", doc->title},
          {"width", s.size.width()},
          {"height", s.size.height()},
          {"profile", s.space.isValid() ? s.space.description() : "未标记 RGB"},
          {"layers", list},
          {"active", s.active},
          {"name", layer.name},
          {"kind", int(layer.kind)},
          {"mode", int(layer.mode)},
          {"opacity", layer.opacity},
          {"amount", layer.amount},
          {"curve", curve},
          {"history", doc->labels()},
          {"step", doc->position()},
          {"selected", !doc->selection.empty()},
          {"text", t.value},
          {"family", t.family},
          {"size", t.size},
          {"color", t.color},
          {"x", t.origin.x()},
          {"y", t.origin.y()}};
}
void Editor::execute(std::function<Doc()> job, std::function<void(Doc)> accept,
                     bool async) {
  if (working)
    return;
  auto task = [job = std::move(job)]() -> Result {
    try {
      return {job(), {}};
    } catch (const std::exception &e) {
      return {nullptr, QString::fromUtf8(e.what())};
    }
  };
  auto finish = [this, accept = std::move(accept)](Result result) {
    if (working) {
      working = false;
      emit busyChanged();
    }
    if (!result.error.isEmpty())
      emit failed(result.error);
    else
      accept(std::move(result.doc));
    if (!waiting.empty())
      openNext();
  };
  if (!async) {
    finish(task());
    return;
  }
  working = true;
  emit busyChanged();
  QObject::disconnect(&worker, nullptr, this, nullptr);
  connect(&worker, &QFutureWatcher<Result>::finished, this,
          [this, finish] { finish(worker.result()); });
  worker.setFuture(QtConcurrent::run(std::move(task)));
}
void Editor::append(Doc doc) {
  docs << doc;
  active = docs.size() - 1;
  tip.clear();
  emit pixelChanged();
  emit changed();
}
void Editor::create(int width, int height, QColor background) {
  execute(
      [=] {
        auto doc = std::make_shared<Document>(
            mo::create({width, height}, background), "未命名");
        doc->regenerate();
        return doc;
      },
      [this](Doc d) { append(d); }, true);
}
void Editor::sample() {
  execute(
      [] {
        auto doc = std::make_shared<Document>(example(), "示例 · 分层宣传图");
        doc->regenerate();
        return doc;
      },
      [this](Doc d) { append(d); }, false);
}
void Editor::open(QUrl file) {
  if (waiting.size() > 64) {
    emit failed("一次最多打开 64 张图像");
    return;
  }
  waiting << file;
  if (!working)
    openNext();
}
void Editor::openNext() {
  auto file = waiting.takeFirst();
  execute(
      [file] {
        auto doc = std::make_shared<Document>(mo::load(file), file.fileName());
        doc->regenerate();
        return doc;
      },
      [this](Doc d) { append(d); }, true);
}
void Editor::close(int i) {
  if (busy() || i < 0 || i >= docs.size())
    return;
  docs.removeAt(i);
  if (i < active)
    --active;
  active = std::min(active, int(docs.size()) - 1);
  tip.clear();
  emit pixelChanged();
  emit changed();
}
void Editor::switchTo(int i) {
  if (busy() || i < 0 || i >= docs.size() || i == active)
    return;
  active = i;
  tip.clear();
  emit pixelChanged();
  emit changed();
}
void Editor::save(QUrl file, int quality) {
  if (auto doc = current())
    execute(
        [file, quality, doc] {
          mo::save(doc->image, file, quality);
          return doc;
        },
        [this, file](Doc d) {
          d->markSaved();
          emit changed();
          emit notice("已导出合成图像  " + file.fileName());
        },
        true);
}
void Editor::edit(std::function<void(Document &)> operation, bool redraw) {
  auto doc = current();
  if (!doc || working)
    return;
  auto pixels = doc->state().size;
  bool async = qint64(pixels.width()) * pixels.height() >= 1024 * 1024;
  // Publish a completed document only. A failed operation leaves the image,
  // history, selection and the previous view in the same revision.
  execute(
      [copy = std::make_shared<Document>(*doc), op = std::move(operation),
       redraw] {
        op(*copy);
        if (redraw)
          copy->regenerate();
        return copy;
      },
      [this, doc](Doc d) {
        if (current() != doc)
          return;
        if (d->state().size != doc->state().size) {
          d->offset = {};
          d->zoom = 0;
        } else {
          d->offset = doc->offset;
          d->zoom = doc->zoom;
        }
        docs[active] = d;
        emit changed();
      },
      async);
}
void Editor::action(QString op, int index) {
  if (!current() || busy())
    return;
  if (op == "activate") {
    if (index >= 0 && index < current()->state().layers.size()) {
      current()->activate(index);
      emit changed();
    }
    return;
  }
  if (op == "none" || op == "all") {
    edit([op](Document &d) { d.choose(op, {}); }, false);
    return;
  }
  edit([op, index, ink = color](Document &d) {
    if (op == "jump")
      d.jump(index);
    else if (op == "redo")
      d.jump(d.position() + 1);
    else if (op == "undo")
      d.jump(d.position() - 1);
    else if (op == "fill")
      d.paint(ink);
    else if (op == "remove")
      d.remove();
    else if (op == "move")
      d.move(index);
    else if (op == "toggle") {
      auto active = d.state().active;
      d.activate(index);
      d.configure({{"visible", !d.state().current().visible}});
      d.activate(active);
    } else if (op == "add") {
      require(index >= 0 && index <= 4 && index != 1, "图层类型无效");
      Layer l;
      l.kind = Kind(index);
      l.name = QStringList{"图层 " + QString::number(d.state().layers.size()),
                           "文字", "亮度", "曲线", "色相"}[index];
      d.add(l);
    }
  });
}
void Editor::configure(QVariantMap props) {
  edit([props](Document &d) { d.configure(props); });
}
void Editor::writeText(QVariantMap props, bool create) {
  Text text{props["value"].toString(),
            props["family"].toString(),
            props["size"].toInt(),
            props["color"].value<QColor>(),
            {props["x"].toDouble(), props["y"].toDouble()}};
  edit([text, create](Document &d) { d.setText(text, create); });
}
QVariantList Editor::evaluate(QVariantList points) const {
  Curve curve;
  QVariantList samples;
  for (auto p : points) {
    auto list = p.toList();
    curve << QPointF(list.value(0).toDouble(), list.value(1).toDouble());
  }
  try {
    for (auto x : curveLut(curve))
      samples << x;
  } catch (const std::exception &) {
  }
  return samples;
}
void Editor::gesture(QString type, QPolygonF path) {
  if (path.empty() || !current() || busy())
    return;
  if (type == "text") {
    emit textRequested(path.first());
    return;
  }
  if (type == "brush" || type == "eraser")
    edit([=, ink = color, r = radius](Document &d) {
      d.paint(ink, path, r, type == "eraser");
    });
  else if (type == "crop")
    edit([path](Document &d) { d.crop(path.boundingRect()); });
  else
    edit([type, path](Document &d) { d.choose(type, path); }, false);
}
void Editor::inspect(QPoint point, bool pick) {
  QString status;
  if (auto doc = current(); doc && doc->image.rect().contains(point)) {
    auto p = doc->image.pixelColor(point);
    status = QString("X %1   Y %2    RGBA  %3, %4, %5, %6")
                 .arg(point.x())
                 .arg(point.y())
                 .arg(p.red())
                 .arg(p.green())
                 .arg(p.blue())
                 .arg(p.alpha());
    if (pick && p != color) {
      color = p;
      emit colorChanged();
    }
  }
  if (tip != status) {
    tip = status;
    emit pixelChanged();
  }
}
