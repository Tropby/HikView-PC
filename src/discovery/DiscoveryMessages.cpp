#include "discovery/DiscoveryMessages.h"

#include <QHash>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QXmlStreamReader>

namespace {

struct Reply
{
    QString root;
    QHash<QString, QString> values; // first text of every element, by local name
};

std::optional<Reply> readXml(const QByteArray &data)
{
    Reply reply;
    QXmlStreamReader xml(data);
    QString element;
    QString text;
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement:
            element = xml.name().toString();
            text.clear();
            if (reply.root.isEmpty())
                reply.root = element;
            break;
        case QXmlStreamReader::Characters:
            text += xml.text();
            break;
        case QXmlStreamReader::EndElement:
            if (!element.isEmpty() && !reply.values.contains(element))
                reply.values.insert(element, text.trimmed());
            element.clear();
            break;
        default:
            break;
        }
    }
    // Some firmware pads its datagrams, so trailing garbage is no reason to reject them.
    if (reply.root.isEmpty()
        || (xml.hasError() && xml.error() != QXmlStreamReader::NotWellFormedError))
        return std::nullopt;
    return reply;
}

QHostAddress ipv4(const QHostAddress &address)
{
    bool ok = false;
    const quint32 v4 = address.toIPv4Address(&ok);
    return ok && v4 != 0 ? QHostAddress(v4) : QHostAddress();
}

quint16 portOr(const QString &text, quint16 fallback)
{
    bool ok = false;
    const quint16 port = text.toUShort(&ok);
    return ok && port != 0 ? port : fallback;
}

std::optional<DiscoveredDevice> fromSadp(const Reply &reply, const QHostAddress &sender)
{
    const auto &values = reply.values;
    DiscoveredDevice device;
    device.address = ipv4(QHostAddress(values.value("IPv4Address")));
    if (device.address.isNull())
        device.address = ipv4(sender);
    if (device.address.isNull())
        return std::nullopt;
    device.httpPort = portOr(values.value("HttpPort"), 80);
    device.model = values.value("DeviceDescription");
    device.serialNumber = values.value("DeviceSN");
    device.mac = values.value("MAC").toLower().replace(u':', u'-');
    device.activated = values.value("Activated").compare("false", Qt::CaseInsensitive) != 0;
    device.hikvision = true;
    // Alarm panels answer too, but announce zero channels. Missing fields prove nothing.
    device.hasVideo = values.value("AnalogChannelNum") != u"0"
        || values.value("DigitalChannelNum") != u"0";
    return device;
}

// ONVIF puts the details into scope URIs such as onvif://www.onvif.org/name/Front%20Door
QString scopeValue(const QStringList &scopes, const QString &category)
{
    const QString prefix = QStringLiteral("onvif://www.onvif.org/%1/").arg(category);
    for (const QString &scope : scopes) {
        if (scope.startsWith(prefix, Qt::CaseInsensitive))
            return QUrl::fromPercentEncoding(scope.mid(prefix.size()).toUtf8()).trimmed();
    }
    return {};
}

std::optional<DiscoveredDevice> fromOnvif(const Reply &reply, const QHostAddress &sender)
{
    // Only answers carry XAddrs, search requests do not. Other devices such as NAS boxes
    // answer as well, whatever was asked for.
    if (!reply.values.contains("XAddrs")
        || !reply.values.value("Types").contains(u"NetworkVideoTransmitter"))
        return std::nullopt;

    DiscoveredDevice device;
    const auto urls = reply.values.value("XAddrs").simplified().split(u' ', Qt::SkipEmptyParts);
    for (const QString &text : urls) {
        const QUrl url(text);
        const QHostAddress address = ipv4(QHostAddress(url.host()));
        if (address.isNull())
            continue;
        device.address = address;
        device.httpPort = quint16(url.port(80));
        // Devices with several networks list several addresses; prefer the one that answered.
        if (address == ipv4(sender))
            break;
    }
    if (device.address.isNull())
        device.address = ipv4(sender);
    if (device.address.isNull())
        return std::nullopt;

    const auto scopes = reply.values.value("Scopes").simplified().split(u' ', Qt::SkipEmptyParts);
    device.name = scopeValue(scopes, "name");
    device.model = scopeValue(scopes, "hardware");
    static const QRegularExpression hikvisionModel(QStringLiteral("^i?DS-"));
    device.hikvision = device.name.contains("hikvision", Qt::CaseInsensitive)
        || hikvisionModel.match(device.model).hasMatch();
    return device;
}

} // namespace

QByteArray DiscoveryMessages::sadpInquiry()
{
    return R"(<?xml version="1.0" encoding="utf-8"?><Probe><Uuid>)"
        + QUuid::createUuid().toByteArray(QUuid::WithoutBraces).toUpper()
        + "</Uuid><Types>inquiry</Types></Probe>";
}

QByteArray DiscoveryMessages::onvifProbe()
{
    return R"(<?xml version="1.0" encoding="UTF-8"?>)"
           R"(<s:Envelope xmlns:s="http://www.w3.org/2003/05/soap-envelope")"
           R"( xmlns:a="http://schemas.xmlsoap.org/ws/2004/08/addressing")"
           R"( xmlns:d="http://schemas.xmlsoap.org/ws/2005/04/discovery")"
           R"( xmlns:n="http://www.onvif.org/ver10/network/wsdl">)"
           "<s:Header><a:MessageID>uuid:"
        + QUuid::createUuid().toByteArray(QUuid::WithoutBraces)
        + "</a:MessageID><a:To>urn:schemas-xmlsoap-org:ws:2005:04:discovery</a:To>"
          "<a:Action>http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe</a:Action></s:Header>"
          "<s:Body><d:Probe><d:Types>n:NetworkVideoTransmitter</d:Types></d:Probe></s:Body>"
          "</s:Envelope>";
}

std::optional<DiscoveredDevice> DiscoveryMessages::parseReply(const QByteArray &data,
                                                              const QHostAddress &sender)
{
    const auto reply = readXml(data);
    if (!reply)
        return std::nullopt;
    if (reply->root == u"ProbeMatch")
        return fromSadp(*reply, sender);
    if (reply->root == u"Envelope")
        return fromOnvif(*reply, sender);
    return std::nullopt;
}
