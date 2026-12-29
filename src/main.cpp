#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("HikView-PC"));
    QApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    Theme::apply(Settings::load().design);

    MainWindow window;
    window.start();
    return QApplication::exec();
}
