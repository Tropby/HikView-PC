#pragma once

#include <QString>

// The user's preferences, kept in settings.ini.
struct Settings
{
    static constexpr int minimumInterval = 5;
    static constexpr int maximumInterval = 3600;

    enum class Design { System, Light, Dark };

    Design design = Design::System;
    bool startFullScreen = false;
    bool showDevices = true;
    bool cycleScenes = false;
    int cycleInterval = 20; // seconds
    bool keepConnected = true; // cameras of the scenes that are not visible

    static QString defaultPath();
    static Settings load(const QString &path = defaultPath());
    bool save(const QString &path = defaultPath()) const;
};
