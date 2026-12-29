#include "storage/Settings.h"

#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

// Words instead of numbers keep the file readable.
static const std::pair<Settings::Design, QString> designs[] = {
    {Settings::Design::System, QStringLiteral("system")},
    {Settings::Design::Light, QStringLiteral("light")},
    {Settings::Design::Dark, QStringLiteral("dark")},
};

QString Settings::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        + QStringLiteral("/settings.ini");
}

Settings Settings::load(const QString &path)
{
    const QSettings file(path, QSettings::IniFormat);
    Settings result;
    for (const auto &[design, name] : designs) {
        if (file.value("design").toString() == name)
            result.design = design;
    }
    result.startFullScreen = file.value("startFullScreen", result.startFullScreen).toBool();
    result.showDevices = file.value("showDevices", result.showDevices).toBool();
    result.cycleScenes = file.value("cycleScenes", result.cycleScenes).toBool();
    result.keepConnected = file.value("keepConnected", result.keepConnected).toBool();
    result.cycleInterval = std::clamp(file.value("cycleInterval", result.cycleInterval).toInt(),
                                      minimumInterval, maximumInterval);
    return result;
}

bool Settings::save(const QString &path) const
{
    QSettings file(path, QSettings::IniFormat);
    for (const auto &[value, name] : designs) {
        if (value == design)
            file.setValue("design", name);
    }
    file.setValue("startFullScreen", startFullScreen);
    file.setValue("showDevices", showDevices);
    file.setValue("cycleScenes", cycleScenes);
    file.setValue("cycleInterval", cycleInterval);
    file.setValue("keepConnected", keepConnected);
    file.sync();
    return file.status() == QSettings::NoError;
}
