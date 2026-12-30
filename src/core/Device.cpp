#include "core/Device.h"

#include <tuple>

std::optional<Device> Device::fromAddress(const QString &address)
{
    const QString text = address.trimmed();
    const QUrl url(text.contains(QStringLiteral("://")) ? text : QStringLiteral("http://") + text,
                   QUrl::StrictMode);
    const bool https = url.scheme() == u"https";
    const int port = url.port(usualHttpPort(https));
    if (!url.isValid() || (!https && url.scheme() != u"http") || url.host().isEmpty() || port == 0)
        return std::nullopt;
    return Device{.host = url.host(), .httpPort = quint16(port), .https = https};
}

bool Device::isSameAs(const Device &other) const
{
    if (serialNumber.isEmpty() || other.serialNumber.isEmpty())
        return host.compare(other.host, Qt::CaseInsensitive) == 0;

    // Some firmware shortens the serial number in one protocol: "C12345678" instead of
    // "DS-2CD2043G0-I20190715AAWRC12345678".
    const auto &[shorter, longer] = serialNumber.size() < other.serialNumber.size()
        ? std::tie(serialNumber, other.serialNumber)
        : std::tie(other.serialNumber, serialNumber);
    return shorter == longer || (shorter.size() >= 9 && longer.contains(shorter));
}

StreamSource Device::stream(int channel, bool subStream, const Credentials &credentials) const
{
    StreamSource source;
    source.url.setScheme(QStringLiteral("rtsp"));
    source.url.setHost(host);
    source.url.setPort(rtspPort);
    source.url.setPath(StreamSource::channelPath(channel, subStream));
    source.subStream = subStream;
    source.user = credentials.user;
    source.password = credentials.password;
    return source;
}
