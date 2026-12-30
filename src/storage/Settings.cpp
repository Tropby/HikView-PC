#include "storage/Settings.h"

#include <QRegularExpression>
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

static const std::pair<Settings::Language, QString> languages[] = {
    {Settings::Language::System, QStringLiteral("system")},
    {Settings::Language::German, QStringLiteral("de")},
    {Settings::Language::English, QStringLiteral("en")},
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
    for (const auto &[language, name] : languages) {
        if (file.value("language").toString() == name)
            result.language = language;
    }
    static const QRegularExpression color(QStringLiteral("^#[0-9a-f]{6}$"),
                                          QRegularExpression::CaseInsensitiveOption);
    const QString accent = file.value("accent").toString();
    if (color.match(accent).hasMatch())
        result.accent = accent.toLower();
    result.startFullScreen = file.value("startFullScreen", result.startFullScreen).toBool();
    result.showDevices = file.value("showDevices", result.showDevices).toBool();
    result.cycleScenes = file.value("cycleScenes", result.cycleScenes).toBool();
    result.keepConnected = file.value("keepConnected", result.keepConnected).toBool();
    result.showPtz = file.value("showPtz", result.showPtz).toBool();
    result.showMotion = file.value("showMotion", result.showMotion).toBool();
    result.keepAwake = file.value("keepAwake", result.keepAwake).toBool();
    result.locked = file.value("locked", result.locked).toBool();
    result.lock = file.value("lock").toByteArray();
    result.window = file.value("window").toByteArray();
    result.splitter = file.value("splitter").toByteArray();
    result.ptzSpeed = std::clamp(file.value("ptzSpeed", result.ptzSpeed).toInt(), 10, 100);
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
    for (const auto &[value, name] : languages) {
        if (value == language)
            file.setValue("language", name);
    }
    file.setValue("accent", accent);
    file.setValue("startFullScreen", startFullScreen);
    file.setValue("showDevices", showDevices);
    file.setValue("cycleScenes", cycleScenes);
    file.setValue("cycleInterval", cycleInterval);
    file.setValue("keepConnected", keepConnected);
    file.setValue("showPtz", showPtz);
    file.setValue("ptzSpeed", ptzSpeed);
    file.setValue("showMotion", showMotion);
    file.setValue("keepAwake", keepAwake);
    file.setValue("locked", locked);
    file.setValue("lock", lock);
    file.setValue("window", window);
    file.setValue("splitter", splitter);
    file.sync();
    return file.status() == QSettings::NoError;
}
