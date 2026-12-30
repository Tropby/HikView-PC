#pragma once

#include "core/Camera.h"
#include "core/GridLayout.h"

#include <QList>

#include <optional>

struct GridContent
{
    GridLayout layout = GridLayout::Four;
    // Always maxTiles entries. Tiles beyond the current layout keep their camera.
    QList<std::optional<Camera>> cameras = QList<std::optional<Camera>>(maxTiles);

    // Takes over a new address or new channel names. All return whether anything changed.
    bool updateDevice(const Device &device, const QList<Channel> &channels);
    // The device is known by another address or serial number from now on.
    bool replaceDevice(const Device &before, const Device &now);
    bool removeDevice(const Device &device);
};

// A named arrangement of cameras.
struct Scene
{
    QString name;
    GridContent content = {};
};

// All scenes of the user. There is always at least one, and current is always valid.
struct SceneList
{
    QList<Scene> scenes = {{defaultName(1)}};
    int current = 0;

    static QString defaultName(int number); // "Szene 1"
    // "Szene 3", or the next number that is not taken.
    QString freeName() const;
};
