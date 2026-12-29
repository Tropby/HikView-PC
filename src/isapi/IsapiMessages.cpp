#include "isapi/IsapiMessages.h"

#include <QMap>
#include <QXmlStreamReader>

namespace IsapiMessages {

QList<Record> records(const QByteArray &xml, const QString &elementName)
{
    QList<Record> result;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement || reader.name() != elementName)
            continue;
        Record record;
        QString leaf;
        QString text;
        for (int depth = 1; depth > 0 && !reader.atEnd();) {
            switch (reader.readNext()) {
            case QXmlStreamReader::StartElement:
                ++depth;
                leaf = reader.name().toString();
                text.clear();
                break;
            case QXmlStreamReader::Characters:
                text += reader.text();
                break;
            case QXmlStreamReader::EndElement:
                --depth;
                if (!leaf.isEmpty() && !record.contains(leaf))
                    record.insert(leaf, text.trimmed());
                leaf.clear();
                break;
            default:
                break;
            }
        }
        result.append(record);
    }
    return result;
}

QList<Channel> channels(const ChannelDocuments &documents)
{
    const auto byId = [](const QByteArray &xml, const QString &element) {
        QMap<int, Record> map;
        for (const Record &record : records(xml, element)) {
            if (const int id = record.value("id").toInt(); id > 0)
                map.insert(id, record);
        }
        return map;
    };
    const auto proxies = byId(documents.proxyChannels, "InputProxyChannel");
    const auto states = byId(documents.proxyStatus, "InputProxyChannelStatus");
    const auto inputs = byId(documents.videoInputs, "VideoInputChannel");
    const auto streams = byId(documents.streams, "StreamingChannel");

    QMap<int, Channel> result;
    const auto addProxy = [&](int number, int id) {
        const bool offline = states.value(id).value("online") == u"false";
        result.insert(number, {number, proxies.value(id).value("name"), !offline});
    };
    const auto addInput = [&](int number, int id) {
        const Record input = inputs.value(id);
        const bool noSignal = input.value("resDesc").compare("NO VIDEO", Qt::CaseInsensitive) == 0;
        result.insert(number, {number, input.value("name"), !noSignal});
    };

    // The stream list knows the real channel numbers. On hybrid recorders analog inputs and
    // IP cameras are both counted from 1, and only the streams tell which one is meant.
    QList<int> usedProxies;
    for (auto it = streams.begin(); it != streams.end(); ++it) {
        const int number = it.key() / 100;
        if (it.key() % 100 != 1 || number == 0)
            continue;
        const int proxyId = it->value("dynVideoInputChannelID").toInt();
        const int inputId = it->value("videoInputChannelID").toInt();
        if (proxies.contains(proxyId)) {
            addProxy(number, proxyId);
            usedProxies.append(proxyId);
        } else if (proxyId == 0 && inputs.contains(inputId)) {
            addInput(number, inputId);
        } else if (proxies.contains(number)) {
            addProxy(number, number);
            usedProxies.append(number);
        } else if (proxies.isEmpty()) {
            result.insert(number, {number, {}, true});
        } else {
            continue; // unused slot of a recorder
        }
        if (result[number].name.isEmpty())
            result[number].name = it->value("channelName");
    }

    // Fill in what the stream list is missing, or everything if it was not readable.
    if (streams.isEmpty()) {
        for (const int id : inputs.keys())
            addInput(id, id);
    }
    for (const int id : proxies.keys()) {
        if (!usedProxies.contains(id) && !result.contains(id))
            addProxy(id, id);
    }
    return result.values();
}

} // namespace IsapiMessages
