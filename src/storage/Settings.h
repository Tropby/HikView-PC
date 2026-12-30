#pragma once

#include <QByteArray>
#include <QString>

// The user's preferences, kept in settings.ini.
struct Settings
{
    static constexpr int minimumInterval = 5;
    static constexpr int maximumInterval = 3600;

    enum class Design { System, Light, Dark };
    enum class Language { System, German, English };

    Design design = Design::System;
    QString accent = defaultAccent(); // "#rrggbb"
    bool startFullScreen = false;
    bool showDevices = true;
    bool cycleScenes = false;
    int cycleInterval = 20; // seconds
    bool keepConnected = true; // cameras of the scenes that are not visible
    Language language = Language::System;
    bool showPtz = true; // for cameras that can be turned or zoomed
    int ptzSpeed = 50;   // percent
    bool showMotion = true; // mark live pictures whose camera reports motion
    bool keepAwake = true; // screen stays on while video can be seen

    // Nothing can be changed until the password is entered.
    bool locked = false;
    QByteArray lock; // can only be opened with the password, see Secret::seal(); kept after unlocking
    bool isLocked() const { return locked && !lock.isEmpty(); }

    // As Qt describes them. Empty: not known yet.
    QByteArray window;   // place and size
    QByteArray splitter; // width of the device list

    static QString defaultAccent() { return QStringLiteral("#d3202b"); }
    static QString defaultPath();
    static Settings load(const QString &path = defaultPath());
    bool save(const QString &path = defaultPath()) const;
};
