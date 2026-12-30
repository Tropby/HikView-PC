#pragma once

#include "storage/DeviceStore.h"
#include "storage/SceneStore.h"
#include "storage/Settings.h"

#include <QJsonObject>

struct BackupPaths
{
    QString devices = DeviceStore::defaultPath();
    QString scenes = SceneStore::defaultPath();
    QString settings = Settings::defaultPath();
};

// Devices, scenes and settings in a single file, to keep it or to take it to another computer.
//
// Saved passwords can only be read by the same Windows user on the same computer. In the backup
// they are encrypted with a passphrase instead, or left out if there is none.
class Backup
{
public:
    using Paths = BackupPaths;
    enum class Result { Ok, NotReadable, WrongPassphrase, CannotWrite };

    static constexpr int minimumPassphrase = 8;

    // Without a passphrase it contains no passwords.
    static Result save(const QString &file, const QString &passphrase, const Paths &paths = {});

    Result open(const QString &file);
    bool hasPasswords() const { return m_content.contains("passwords"); }
    int deviceCount() const;
    int sceneCount() const;
    // Replaces what is there. The previous files stay beside the new ones, with the ending
    // ".previous". Passwords that are missing in the backup, or skipped by an empty passphrase,
    // are kept if the device is known here.
    Result restore(const QString &passphrase, const Paths &paths = {}) const;

private:
    QJsonObject m_content;
};
