#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("HikView-PC"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    const Settings settings = Settings::load();
    Language::apply(settings.language);
    Theme::apply(settings.design, settings.accent);

    MainWindow window;
    window.start();
    return QApplication::exec();
}
