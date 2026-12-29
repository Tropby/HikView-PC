#pragma once

#include "core/Device.h"

#include <QByteArray>
#include <QHash>
#include <QList>

// Reads the XML documents of Hikvision's ISAPI.
namespace IsapiMessages {

using Record = QHash<QString, QString>;

// One record per element with the given name. It maps the local names of all nested
// elements to their text; if a name occurs repeatedly, the first one counts.
QList<Record> records(const QByteArray &xml, const QString &elementName);

struct ChannelDocuments
{
    QByteArray proxyChannels; // ContentMgmt/InputProxy/channels: IP cameras of a recorder
    QByteArray proxyStatus;   // ContentMgmt/InputProxy/channels/status
    QByteArray videoInputs;   // System/Video/inputs/channels: own or analog inputs
    QByteArray streams;       // Streaming/channels
};

// Combines whatever the device or the account's permissions made available.
QList<Channel> channels(const ChannelDocuments &documents);

} // namespace IsapiMessages
