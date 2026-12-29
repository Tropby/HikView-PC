#pragma once

#include "core/Device.h"

// One channel of a device, the thing that can be put into a tile of the grid.
struct Camera
{
    Device device;
    int channel = 1;
    QString name = {};

    bool isSameAs(const Camera &other) const
    {
        return channel == other.channel && device.isSameAs(other.device);
    }
    QString title() const
    {
        return (name.isEmpty() ? QString::number(channel) : name) + QStringLiteral(" (")
            + (device.title.isEmpty() ? device.host : device.title) + u')';
    }
};
