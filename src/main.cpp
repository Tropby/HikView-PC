#include "system/SingleInstance.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("HikView-PC"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    SingleInstance instance(QStringLiteral("HikView-PC"));
    if (!instance.start())
        return 0;
    const Settings settings = Settings::load();
    Language::apply(settings.language);
    Theme::apply(settings.design, settings.accent);

    MainWindow window;
    window.start();
    return QApplication::exec();
}
