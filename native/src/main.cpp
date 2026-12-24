#include "surface.hpp"
#include <fang/application.hpp>
int main(int argc, char **argv) {
  fang::Application app(argc, argv, QStringLiteral("百工·墨"));
  qmlRegisterType<Surface>("Baigong.Mo", 1, 0, "Surface");
  Editor editor;
  return app.run(editor);
}
