#include "storage/Json.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>

namespace Json {

QJsonObject fromDevice(const Device &device)
{
    QJsonObject object{{"serialNumber", device.serialNumber},
                       {"host", device.host},
                       {"httpPort", device.httpPort},
                       {"rtspPort", device.rtspPort},
                       {"title", device.title},
                       {"name", device.name}};
    if (device.https) {
        object.insert("https", true);
        object.insert("certificate", QString::fromLatin1(device.certificate));
    }
    return object;
}

std::optional<Device> toDevice(const QJsonObject &object)
{
    Device device;
    device.serialNumber = object.value("serialNumber").toString();
    device.host = object.value("host").toString();
    device.httpPort = quint16(object.value("httpPort").toInt(80));
    device.rtspPort = quint16(object.value("rtspPort").toInt(554));
    device.title = object.value("title").toString();
    device.name = object.value("name").toString();
    device.https = object.value("https").toBool();
    device.certificate = object.value("certificate").toString().toLatin1();
    if (device.host.isEmpty())
        return std::nullopt;
    return device;
}

QJsonObject fromCamera(const Camera &camera)
{
    return {{"device", fromDevice(camera.device)},
            {"channel", camera.channel},
            {"name", camera.name}};
}

std::optional<Camera> toCamera(const QJsonObject &object)
{
    const auto device = toDevice(object.value("device").toObject());
    const int channel = object.value("channel").toInt();
    if (!device || channel < 1)
        return std::nullopt;
    return Camera{*device, channel, object.value("name").toString()};
}

ReadResult read(const QString &path, const QStringList &arrays, QJsonObject &object)
{
    QFile file(path);
    if (!file.exists())
        return ReadResult::Missing;
    if (file.open(QIODevice::ReadOnly))
        object = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    if (std::ranges::any_of(arrays, [&](const QString &name) { return object.value(name).isArray(); }))
        return ReadResult::Ok;
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    QFile::rename(path, path + u'.' + stamp + QStringLiteral(".bak"));
    object = {};
    return ReadResult::Damaged;
}

bool write(const QString &path, const QJsonObject &object)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    // QSaveFile replaces the old file only after the new one is complete.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(object).toJson());
    return file.commit();
}

} // namespace Json
