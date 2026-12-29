#pragma once

#include <QHostAddress>
#include <QList>
#include <QString>

// A device that answered a network search. Fields a protocol does not provide stay empty.
struct DiscoveredDevice
{
    QHostAddress address;
    QList<QHostAddress> otherAddresses; // e.g. a camera connected by cable and Wi-Fi
    quint16 httpPort = 80;
    QString model;
    QString name;
    QString serialNumber;
    QString mac;            // only known from SADP
    bool activated = true;  // false: factory state, no password set yet
    bool hikvision = false;
    bool hasVideo = true;   // false: alarm panels and the like

    bool operator==(const DiscoveredDevice &) const = default;
};

// Adds the device or completes the entry of the same one, keeping the list sorted by address.
// The serial number identifies a device: with cable and Wi-Fi it has two MACs and maybe two
// addresses, while several new cameras can share one factory address.
void mergeDevice(QList<DiscoveredDevice> &devices, const DiscoveredDevice &device);

// Whether one of this computer's networks contains the address.
bool isInLocalNetwork(const QHostAddress &address);
