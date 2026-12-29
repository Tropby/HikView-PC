#include "discovery/DiscoveredDevice.h"

#include <QNetworkInterface>

#include <algorithm>

namespace {

bool isSameDevice(const DiscoveredDevice &a, const DiscoveredDevice &b)
{
    if (!a.serialNumber.isEmpty() && !b.serialNumber.isEmpty())
        return a.serialNumber == b.serialNumber;
    if (!a.mac.isEmpty() && !b.mac.isEmpty())
        return a.mac == b.mac;
    return a.address == b.address || a.otherAddresses.contains(b.address);
}

quint32 sortKey(const QHostAddress &address)
{
    return address.toIPv4Address();
}

// The lowest address becomes the main one, whatever order the answers arrive in.
void addAddress(DiscoveredDevice &device, const QHostAddress &address)
{
    if (address == device.address || device.otherAddresses.contains(address))
        return;
    device.otherAddresses.append(address);
    if (sortKey(address) < sortKey(device.address))
        std::swap(device.address, device.otherAddresses.last());
    std::ranges::sort(device.otherAddresses, {}, sortKey);
}

} // namespace

void mergeDevice(QList<DiscoveredDevice> &devices, const DiscoveredDevice &device)
{
    const auto it = std::ranges::find_if(
        devices, [&](const DiscoveredDevice &d) { return isSameDevice(d, device); });
    if (it == devices.end()) {
        devices.append(device);
    } else {
        // SADP (which always knows the MAC) is more precise than ONVIF, so its data wins.
        const bool replace = it->mac.isEmpty() && !device.mac.isEmpty();
        DiscoveredDevice merged = replace ? device : *it;
        const DiscoveredDevice other = replace ? *it : device;
        const auto fill = [&](QString DiscoveredDevice::*field) {
            if ((merged.*field).isEmpty())
                merged.*field = other.*field;
        };
        fill(&DiscoveredDevice::model);
        fill(&DiscoveredDevice::name);
        fill(&DiscoveredDevice::serialNumber);
        merged.hikvision |= other.hikvision;
        addAddress(merged, other.address);
        for (const QHostAddress &address : other.otherAddresses)
            addAddress(merged, address);
        *it = merged;
    }
    std::ranges::stable_sort(devices, {},
                             [](const DiscoveredDevice &d) { return sortKey(d.address); });
}

bool isInLocalNetwork(const QHostAddress &address)
{
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &interface : interfaces) {
        if (!interface.flags().testFlag(QNetworkInterface::IsUp))
            continue;
        const auto entries = interface.addressEntries();
        for (const QNetworkAddressEntry &entry : entries) {
            if (address.isInSubnet(entry.ip(), entry.prefixLength()))
                return true;
        }
    }
    return false;
}
