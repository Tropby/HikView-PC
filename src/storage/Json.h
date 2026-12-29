#pragma once

#include "core/Camera.h"

#include <QJsonObject>

#include <optional>

// Shared parts of the settings files.
namespace Json {

QJsonObject fromDevice(const Device &device);
std::optional<Device> toDevice(const QJsonObject &object);
QJsonObject fromCamera(const Camera &camera);
std::optional<Camera> toCamera(const QJsonObject &object);

enum class ReadResult { Ok, Missing, Damaged };

// Reads a file that has to contain an array with one of the given names. A damaged file is renamed
// to a backup, because the next save would otherwise destroy what is left of it.
ReadResult read(const QString &path, const QStringList &arrays, QJsonObject &object);
bool write(const QString &path, const QJsonObject &object);

} // namespace Json
