#include "storage/DeviceStore.h"

#include "storage/Json.h"
#include "storage/Secret.h"

#include <QJsonArray>
#include <QStandardPaths>

DeviceStore::DeviceStore(const QString &path) : m_path(path) {}

QString DeviceStore::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        + QStringLiteral("/devices.json");
}

DeviceStore::LoadResult DeviceStore::load()
{
    m_entries.clear();
    QJsonObject root;
    if (Json::read(m_path, {"devices"}, root) == Json::ReadResult::Damaged)
        return LoadResult::Damaged;

    LoadResult result = LoadResult::Ok;
    const QJsonArray devices = root.value("devices").toArray();
    for (const QJsonValue &value : devices) {
        const QJsonObject object = value.toObject();
        const auto device = Json::toDevice(object);
        if (!device)
            continue;
        Entry entry{*device, object.value("user").toString(), {}, {}};
        if (object.contains("password")) {
            entry.password = Secret::decrypt(object.value("password").toString());
            if (!entry.password)
                result = LoadResult::PasswordsUnreadable;
        }
        const QJsonArray channels = object.value("channels").toArray();
        for (const QJsonValue &channel : channels) {
            if (const int number = channel["number"].toInt(); number > 0)
                entry.channels.append({number, channel["name"].toString(), true});
        }
        m_entries.append(entry);
    }
    return result;
}

bool DeviceStore::replace(const Device &before, const Entry &entry)
{
    for (Entry &existing : m_entries) {
        if (existing.device.isSameAs(before)) {
            existing = entry;
            return write();
        }
    }
    m_entries.append(entry);
    return write();
}

bool DeviceStore::remove(const Device &device)
{
    if (m_entries.removeIf([&](const Entry &e) { return e.device.isSameAs(device); }) == 0)
        return true;
    return write();
}

bool DeviceStore::write()
{
    QJsonArray devices;
    for (const Entry &entry : std::as_const(m_entries)) {
        QJsonObject object = Json::fromDevice(entry.device);
        object.insert("user", entry.user);
        if (entry.password) {
            const auto encrypted = Secret::encrypt(*entry.password);
            if (!encrypted)
                return false;
            object.insert("password", *encrypted);
        }
        QJsonArray channels;
        for (const Channel &channel : entry.channels)
            channels.append(QJsonObject{{"number", channel.number}, {"name", channel.name}});
        object.insert("channels", channels);
        devices.append(object);
    }
    return Json::write(m_path, {{"version", 1}, {"devices", devices}});
}
