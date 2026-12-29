#include "ui/Language.h"

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

void Language::apply(Settings::Language language)
{
    const QLocale system = QLocale::system();
    // The language in which Windows is shown; the format of numbers can be a different one.
    const bool systemIsGerman = system.uiLanguages().value(0).startsWith(QStringLiteral("de"));
    const bool german = language == Settings::Language::German
        || (language == Settings::Language::System && systemIsGerman);
    // Keeps Austrian or Australian formats.
    const QLocale::Language wanted = german ? QLocale::German : QLocale::English;
    QLocale::setDefault(system.language() == wanted
                            ? system
                            : QLocale(wanted, german ? QLocale::Germany : QLocale::UnitedKingdom));

    // For German only the dialogs that come with Qt need a translation.
    static QTranslator translator;
    QCoreApplication::removeTranslator(&translator);
    if (translator.load(german ? QStringLiteral("qt_de") : QStringLiteral("hikview_en"),
                        QCoreApplication::applicationDirPath() + QStringLiteral("/translations")))
        QCoreApplication::installTranslator(&translator);
}
