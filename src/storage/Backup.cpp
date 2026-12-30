#include "storage/Backup.h"

#include "storage/Json.h"
#include "storage/Secret.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <algorithm>

namespace {

constexpr int formatVersion = 1;
constexpr qint64 maxSize = 20'000'000;

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The stores read files, so that everything goes through the same checks as usual.
bool put(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.flush();
}

// All files or none.
bool replaceFiles(const QStringList &paths)
{
    QStringList done;
    for (const QString &path : paths) {
        const QString previous = path + QStringLiteral(".previous");
        QFile::remove(previous);
        const bool kept = !QFile::exists(path) || QFile::rename(path, previous);
        if (kept && QFile::rename(path + QStringLiteral(".new"), path)) {
            done << path;
            continue;
        }
        if (!QFile::exists(path))
            QFile::rename(previous, path);
        for (const QString &undo : std::as_const(done)) {
            QFile::remove(undo);
            QFile::rename(undo + QStringLiteral(".previous"), undo);
        }
        return false;
    }
    return true;
}

} // namespace

Backup::Result Backup::save(const QString &file, const QString &passphrase, const Paths &paths)
{
    QTemporaryDir folder;
    if (!folder.isValid())
        return Result::CannotWrite;
    // Copies, because a damaged file would be renamed when it is read.
    const QString copy = folder.filePath(QStringLiteral("copy"));
    if (QFile::exists(paths.devices) && !QFile::copy(paths.devices, copy))
        return Result::NotReadable;
    DeviceStore store(copy);
    if (store.load() == DeviceStore::LoadResult::Damaged)
        return Result::NotReadable;
    QJsonArray devices;
    QJsonArray passwords;
    for (const DeviceStore::Entry &entry : store.entries()) {
        QJsonObject object = Json::fromDevice(entry.device);
        object.insert("user", entry.user);
        QJsonArray channels;
        for (const Channel &channel : entry.channels)
            channels.append(QJsonObject{{"number", channel.number}, {"name", channel.name}});
        object.insert("channels", channels);
        devices.append(object);
        passwords.append(entry.password ? QJsonValue(*entry.password) : QJsonValue());
    }
    // Where the window is and who may change something belongs to this computer.
    Settings settings = Settings::load(paths.settings);
    settings.window.clear();
    settings.locked = false;
    settings.lock.clear();
    settings.splitter.clear();
    const QString settingsFile = folder.filePath(QStringLiteral("settings.ini"));
    if (!settings.save(settingsFile))
        return Result::CannotWrite;

    QJsonObject content{{"program", "HikView-PC"},
                        {"version", formatVersion},
                        {"devices", devices},
                        {"scenes", QJsonDocument::fromJson(contentOf(paths.scenes)).object()},
                        {"settings", QString::fromUtf8(contentOf(settingsFile))}};
    if (!passphrase.isEmpty()) {
        const auto sealed = Secret::seal(QJsonDocument(passwords).toJson(QJsonDocument::Compact), passphrase);
        if (!sealed)
            return Result::CannotWrite;
        content.insert("passwords", QString::fromLatin1(*sealed));
    }
    return Json::write(file, content) ? Result::Ok : Result::CannotWrite;
}

Backup::Result Backup::open(const QString &file)
{
    m_content = {};
    if (QFileInfo(file).size() > maxSize)
        return Result::NotReadable;
    const QJsonObject content = QJsonDocument::fromJson(contentOf(file)).object();
    if (content.value("program").toString() != QStringLiteral("HikView-PC")
        || content.value("version").toInt() != formatVersion || !content.value("devices").isArray())
        return Result::NotReadable;
    m_content = content;
    return Result::Ok;
}

int Backup::deviceCount() const { return int(m_content.value("devices").toArray().size()); }

int Backup::sceneCount() const
{
    return int(m_content.value("scenes").toObject().value("scenes").toArray().size());
}

Backup::Result Backup::restore(const QString &passphrase, const Paths &paths) const
{
    if (m_content.isEmpty())
        return Result::NotReadable;
    QJsonArray passwords;
    if (hasPasswords() && !passphrase.isEmpty()) {
        const auto opened = Secret::unseal(m_content.value("passwords").toString().toLatin1(), passphrase);
        if (!opened)
            return Result::WrongPassphrase;
        passwords = QJsonDocument::fromJson(*opened).array();
    }

    QTemporaryDir folder;
    if (!folder.isValid())
        return Result::CannotWrite;
    const QString copy = folder.filePath(QStringLiteral("copy"));
    QFile::copy(paths.devices, copy);
    DeviceStore present(copy);
    present.load();

    const QString ending = QStringLiteral(".new");
    for (const QString &path : {paths.devices, paths.scenes, paths.settings})
        QFile::remove(path + ending);
    if (!Json::write(paths.devices + ending, {{"version", 1}, {"devices", QJsonArray()}}))
        return Result::CannotWrite;
    DeviceStore store(paths.devices + ending);
    const QJsonArray devices = m_content.value("devices").toArray();
    for (qsizetype i = 0; i < devices.size(); ++i) {
        const QJsonObject object = devices.at(i).toObject();
        const auto device = Json::toDevice(object);
        if (!device)
            continue;
        DeviceStore::Entry entry{*device, object.value("user").toString(), {}, {}};
        const QJsonArray channels = object.value("channels").toArray();
        for (const QJsonValue &channel : channels) {
            if (const int number = channel["number"].toInt(); number > 0)
                entry.channels.append({number, channel["name"].toString(), true});
        }
        if (passwords.at(i).isString()) {
            entry.password = passwords.at(i).toString();
        } else {
            for (const DeviceStore::Entry &known : present.entries()) {
                // The password must not go to a different address than before.
                if (known.device.isSameAs(*device) && known.device.host == device->host
                    && known.user == entry.user)
                    entry.password = known.password;
            }
        }
        if (!store.save(entry))
            return Result::CannotWrite;
    }

    SceneStore scenes(paths.scenes + ending);
    if (!Json::write(scenes.path(), m_content.value("scenes").toObject()) || !scenes.save(scenes.load()))
        return Result::CannotWrite;

    const QString settingsFile = folder.filePath(QStringLiteral("settings.ini"));
    if (!put(settingsFile, m_content.value("settings").toString().toUtf8()))
        return Result::CannotWrite;
    Settings settings = Settings::load(settingsFile);
    const Settings before = Settings::load(paths.settings);
    settings.window = before.window;
    settings.locked = before.locked;
    settings.lock = before.lock;
    settings.splitter = before.splitter;
    if (!settings.save(paths.settings + ending))
        return Result::CannotWrite;
    return replaceFiles({paths.devices, paths.scenes, paths.settings}) ? Result::Ok : Result::CannotWrite;
}
