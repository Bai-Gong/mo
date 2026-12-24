#pragma once
#include "document.hpp"
#include <QFutureWatcher>
#include <QObject>
#include <memory>
class Editor : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList tabs READ tabs NOTIFY changed)
  Q_PROPERTY(int index READ index NOTIFY changed)
  Q_PROPERTY(QVariantMap info READ info NOTIFY changed)
  Q_PROPERTY(QStringList fonts READ fonts CONSTANT)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(bool modified READ modified NOTIFY changed)
  Q_PROPERTY(QString pixel READ pixel NOTIFY pixelChanged)
  Q_PROPERTY(QColor color MEMBER color NOTIFY colorChanged)
  Q_PROPERTY(double radius MEMBER radius NOTIFY radiusChanged)
  Q_PROPERTY(QString tool MEMBER tool NOTIFY toolChanged)
  using Document = mo::Document;
  using Doc = std::shared_ptr<Document>;
  QList<Doc> docs;
  int active = -1;
  QString tip;
  bool working = false;
  struct Result {
    Doc doc;
    QString error;
  };
  QFutureWatcher<Result> worker;
  QList<QUrl> waiting;
  void execute(std::function<Doc()> job, std::function<void(Doc)> accept,
               bool async);
  void append(Doc doc);
  void openNext();
  void edit(std::function<void(Document &)> operation, bool redraw = true);

public:
  Editor();
  QColor color{"#176d65"};
  double radius = 12;
  QString tool = "hand";
  Doc current() const { return docs.value(active); }
  int index() const { return active; }
  bool busy() const { return working; }
  bool modified() const;
  QString pixel() const { return tip; }
  QStringList fonts() const;
  QVariantList tabs() const;
  QVariantMap info() const;
  void gesture(QString type, QPolygonF path);
  void inspect(QPoint point, bool pick);
  Q_INVOKABLE void create(int width, int height, QColor background);
  Q_INVOKABLE void sample();
  Q_INVOKABLE void open(QUrl file);
  Q_INVOKABLE void close(int index);
  Q_INVOKABLE void switchTo(int index);
  Q_INVOKABLE void save(QUrl file, int quality);
  Q_INVOKABLE void action(QString op, int index = -1);
  Q_INVOKABLE void configure(QVariantMap props);
  Q_INVOKABLE void writeText(QVariantMap props, bool create);
  Q_INVOKABLE QVariantList evaluate(QVariantList points) const;
signals:
  void changed();
  void busyChanged();
  void colorChanged();
  void radiusChanged();
  void pixelChanged();
  void toolChanged();
  void failed(QString reason);
  void notice(QString detail);
  void textRequested(QPointF location);
};
