#include "surface.hpp"
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <fang/files.hpp>
using namespace mo;
namespace {
QByteArray bytes(const QImage &image) {
  return {reinterpret_cast<const char *>(image.constBits()),
          image.sizeInBytes()};
}
} // namespace
class InkTests : public QObject {
  Q_OBJECT
private slots:
  void reference() {
    auto ref =
        fang::read(QUrl::fromLocalFile(QFINDTESTDATA("v1.rgba")), {}, 4320);
    auto state = create({12, 9}, {21, 72, 180, 143});
    int count = 0;
    auto check = [&] {
      auto data = bytes(composite(state));
      auto frame = ref.mid(count++ * 432, 432);
      if (frame != data) {
        for (int i = 0; i < 432; i++)
          if (data[i] != frame[i]) {
            qWarning() << "step" << count << "byte" << i << "want"
                       << uchar(frame[i]) << "actual" << uchar(data[i]);
            break;
          }
      }
      QCOMPARE(data, frame);
    };
    auto rect = mo::select(state.size, "rect", {{2.25, .5}, {9.75, 6.7}});
    QVERIFY(apply(state.current().pixels, rect, {212, 104, 22, 191}));
    check();
    Layer layer;
    layer.pixels = blank(state.size);
    auto ellipse =
        mo::select(state.size, "ellipse", {{1.5, .75}, {10.5, 7.25}});
    QVERIFY(apply(layer.pixels, ellipse, {114, 80, 235, 216}));
    layer.opacity = .8f;
    state.layers.append(layer);
    state.active = 1;
    for (auto mode :
         {Mode::Normal, Mode::Multiply, Mode::Screen, Mode::Overlay}) {
      state.current().mode = mode;
      check();
    }
    auto lasso =
        mo::select(state.size, "lasso",
                   {{.2, 1.1}, {11, 2}, {2.5, 8.1}, {8, .3}, {6, 8.9}});
    QVERIFY(apply(state.current().pixels, lasso, {231, 84, 119, 196},
                  {{0, 0}, {11, 8}, {1, 4}}, 1.8));
    check();
    QVERIFY(apply(state.current().pixels, {}, Qt::black, {{6, 4}}, 1.25, true));
    check();
    for (auto kind : {Kind::Brightness, Kind::Curves, Kind::Hue}) {
      Layer l;
      l.kind = kind;
      l.amount = kind == Kind::Hue ? 18.f : .12f;
      l.curve = {{0, 0}, {96, 64}, {160, 208}, {255, 255}};
      state.layers.append(l);
      check();
    }
    QCOMPARE(count, 10);
  }
  void history() {
    Document d(create({120, 90}, Qt::white), "测试");
    QList<QByteArray> results;
    auto record = [&] {
      d.regenerate();
      results << bytes(d.image);
    };
    record();
    d.choose("ellipse", {{3, 2}, {99, 79}});
    d.paint(Qt::red);
    record();
    Layer layer;
    layer.name = "前景";
    d.add(layer);
    record();
    d.paint(Qt::blue, {{7, 19}, {51, 70}}, 14);
    record();
    d.configure({{"mode", 2}, {"opacity", .4}});
    record();
    d.move(0);
    record();
    d.move(1);
    record();
    d.setText({"百工·墨", "", 21, Qt::black, {32, 30}}, true);
    record();
    auto beforeText = d.state().current().text;
    d.markSaved();
    int saved = d.position();
    d.crop({23.1, 12.7, 75.1, 50.8});
    record();
    QCOMPARE(d.state().current().text.origin, QPointF(9, 17));
    QCOMPARE(d.state().size, QSize(75, 51));
    QVERIFY(d.selection.empty());
    QVERIFY(d.dirty());
    auto spec = d.state().current().text;
    spec.color = Qt::green;
    d.setText(spec, false);
    record();
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, d.paint(Qt::yellow));
    d.remove();
    record();
    QCOMPARE(d.position(), results.size() - 1);
    for (int pass = 0; pass < 3; pass++) {
      for (int n = results.size() - 1; n >= 0; n--) {
        d.jump(n);
        d.regenerate();
        QCOMPARE(bytes(d.image), results[n]);
        QCOMPARE(d.dirty(), n != saved);
        if (n == saved)
          QVERIFY(d.state().current().text == beforeText);
      }
      for (int n = 0; n < results.size(); n++) {
        d.jump(n);
        d.regenerate();
        QCOMPARE(bytes(d.image), results[n]);
      }
    }
    d.jump(0);
    QVERIFY_THROWS_EXCEPTION(std::runtime_error, d.remove());
    d.paint(Qt::yellow);
    QCOMPARE(d.labels().size(), 2);
    for (int i = 0; i < 60; i++)
      d.paint(i % 2 ? Qt::green : Qt::magenta);
    QCOMPARE(d.position(), 50);
    d.jump(0);
    d.regenerate();
    QCOMPARE(d.image.pixelColor(10, 10), QColor(Qt::green));
  }
  void poster() {
    Document doc(example(), "海报");
    QCOMPARE(doc.state().layers.size(), 9);
    auto adjusted = composite(doc.state());
    int bright = 0, sub = 0;
    for (int y = 150; y < 255; y++)
      for (int x = 100; x < 390; x++) {
        auto color = adjusted.pixelColor(x, y);
        if (y < 210 && color.red() > 200 && color.blue() > 200 &&
            color.green() > 200)
          ++bright;
        if (y >= 225 && color.red() > 180 && color.green() > 180)
          ++sub;
      }
    QVERIFY(bright > 500);
    QVERIFY(sub > 200);
    QVERIFY(adjusted.pixelColor(368, 64).red() > 150);
    QVERIFY(adjusted.pixelColor(368, 64).blue() < 120);
    QTemporaryDir dir;
    auto path = QUrl::fromLocalFile(dir.filePath("海报.png"));
    mo::save(adjusted, path, 90);
    QCOMPARE(bytes(composite(load(path))), bytes(adjusted));
    for (int i = 4; i <= 6; i++) {
      doc.activate(i);
      doc.configure({{"visible", false}});
    }
    QCOMPARE(composite(doc.state()).pixelColor(60, 100), QColor(100, 149, 237));
    doc.jump(0);
    QCOMPARE(bytes(composite(doc.state())), bytes(adjusted));
  }
  void editor() {
    QTemporaryDir dir;
    Editor ed;
    Surface surface;
    surface.setWidth(860);
    surface.setHeight(620);
    surface.setEditor(&ed);
    QSignalSpy errors(&ed, &Editor::failed);
    QCOMPARE(ed.tabs().size(), 1);
    auto first = ed.current();
    auto good = QUrl::fromLocalFile(dir.filePath("图片.png"));
    auto bad = QUrl::fromLocalFile(dir.filePath("损坏.jpg"));
    fang::save(bad, {}, "invalid");
    save(first->image, good, 90);
    ed.open(bad);
    ed.open(good);
    QTRY_VERIFY(!ed.busy());
    QCOMPARE(errors.size(), 1);
    QCOMPARE(ed.tabs().size(), 2);
    surface.scaleTo(100);
    QCOMPARE(surface.zoom(), 32.);
    surface.scaleTo(.001);
    QCOMPARE(surface.zoom(), .01);
    surface.scaleTo(2);
    QPointF anchor(312, 224);
    auto before = surface.positionInImage(anchor);
    QWheelEvent wheel(anchor, anchor, {}, QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::ScrollUpdate, false);
    QCoreApplication::sendEvent(&surface, &wheel);
    QVERIFY(QLineF(before, surface.positionInImage(anchor)).length() < 1e-9);
    double z = surface.zoom();
    ed.switchTo(0);
    QCOMPARE(ed.current(), first);
    QVERIFY(surface.zoom() != z);
    ed.switchTo(1);
    QCOMPARE(surface.zoom(), z);
    ed.setProperty("tool", "brush");
    ed.setProperty("color", QColor(Qt::red));
    auto mouse = [&](QEvent::Type type, QPointF point) {
      QMouseEvent event(type, point, point, Qt::LeftButton, Qt::LeftButton,
                        Qt::NoModifier);
      QCoreApplication::sendEvent(&surface, &event);
    };
    mouse(QEvent::MouseButtonPress, anchor);
    mouse(QEvent::MouseMove, anchor + QPointF(10, 4));
    mouse(QEvent::MouseButtonRelease, anchor + QPointF(15, 4));
    QVERIFY(ed.modified());
    QCOMPARE(ed.current()->image.pixelColor(before.toPoint()), QColor(Qt::red));
    ed.action("undo");
    QVERIFY(!ed.modified());
    ed.action("add", 2);
    ed.configure({{"amount", .3}});
    ed.gesture("brush", {{30, 30}});
    QCOMPARE(errors.size(), 2);
    auto prior = ed.current();
    ed.save(bad, 90);
    QTRY_VERIFY(!ed.busy());
    QCOMPARE(ed.current(), prior);
    ed.close(1);
    ed.close(0);
    QVERIFY(!ed.current());
    ed.create(2048, 1024, Qt::transparent);
    QTRY_VERIFY(!ed.busy());
    ed.action("fill");
    QTRY_VERIFY(!ed.busy());
    QCOMPARE(ed.current()->image.pixelColor(500, 500), QColor(Qt::red));
  }
  void workspace() {
    QQuickStyle::setStyle("Basic");
    qmlRegisterType<Surface>("Baigong.Mo", 1, 0, "Surface");
    Editor backend;
    QQmlApplicationEngine engine;
    engine.addImportPath(FANG_IMPORT_DIR);
    engine.rootContext()->setContextProperty("backend", &backend);
    QSignalSpy warnings(&engine, &QQmlEngine::warnings);
    engine.load(QUrl::fromLocalFile(QFINDTESTDATA("../Main.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto root = engine.rootObjects().first();
    auto panel = root->findChild<QObject *>("layers");
    QVERIFY(panel);
    QCOMPARE(panel->property("kind").toInt(), int(Kind::Text));
    backend.action("activate", 5);
    QCOMPARE(panel->property("kind").toInt(), int(Kind::Curves));
    QTest::qWait(35);
    backend.gesture("text", {{15, 15}});
    auto dialog = root->findChild<QObject *>("textBox");
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
    backend.close(0);
    QTest::qWait(40);
    backend.sample();
    QCOMPARE(panel->property("kind").toInt(), int(Kind::Text));
    QCOMPARE(warnings.count(), 0);
  }
  void io() {
    QTemporaryDir dir;
    auto state = create({100, 50}, QColor(165, 97, 42, 152));
    state.space = QColorSpace(QColorSpace::DisplayP3);
    auto px = composite(state);
    for (auto name : {"色彩空间.png", "色彩空间.jpg"}) {
      auto file = QUrl::fromLocalFile(dir.filePath(name));
      save(px, file, 98);
      auto reloaded = load(file);
      QCOMPARE(reloaded.size, state.size);
      QCOMPARE(reloaded.space.iccProfile(), state.space.iccProfile());
      if (QString(name).endsWith("png"))
        QCOMPARE(bytes(composite(reloaded)), bytes(px));
      else {
        auto color = composite(reloaded).pixelColor(5, 5);
        QVERIFY(std::abs(color.red() - 165) < 3);
        QCOMPARE(color.alpha(), 255);
      }
    }
  }
};
QTEST_MAIN(InkTests)
#include "ink.moc"
