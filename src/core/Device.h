#pragma once

#include "core/StreamSource.h"

#include <QString>

#include <optional>

struct Credentials
{
    QString user;
    QString password;
};

struct Channel
{
    int number = 0;
    QString name = {};
    bool online = true;

    bool operator==(const Channel &) const = default;
};

// How to reach a camera or recorder, wherever that knowledge came from.
struct Device
{
    QString serialNumber = {};
    QString host = {};
    quint16 httpPort = 80; // of the web server, also if it speaks HTTPS
    quint16 rtspPort = 554;
    QString title = {}; // what the device calls itself, usually its model
    QString name = {};  // given by the user; may be empty
    bool https = false;
    // Fingerprint of the certificate the user trusts. Devices issue it themselves, so nobody else
    // vouches for it.
    QByteArray certificate = {};

    QString displayName() const { return !name.isEmpty() ? name : !title.isEmpty() ? title : host; }

    // Understands "192.168.1.64", "host:8080", "http://host:8080" and the same with https; the port
    // is the web port.
    static std::optional<Device> fromAddress(const QString &address);
    static quint16 usualHttpPort(bool https) { return https ? 443 : 80; }
    // The serial number decides if both are known, because addresses may be reassigned.
    bool isSameAs(const Device &other) const;
    StreamSource stream(int channel, bool subStream, const Credentials &credentials) const;
};
