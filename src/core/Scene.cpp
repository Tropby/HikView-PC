#include "core/Scene.h"

#include <QCoreApplication>

#include <algorithm>

bool GridContent::updateDevice(const Device &device, const QList<Channel> &channels)
{
    bool changed = false;
    for (auto &camera : cameras) {
        if (!camera || !camera->device.isSameAs(device))
            continue;
        camera->device = device;
        for (const Channel &channel : channels) {
            if (channel.number == camera->channel)
                camera->name = channel.name;
        }
        changed = true;
    }
    return changed;
}

bool GridContent::replaceDevice(const Device &before, const Device &now)
{
    bool changed = false;
    for (auto &camera : cameras) {
        if (camera && camera->device.isSameAs(before)) {
            camera->device = now;
            changed = true;
        }
    }
    return changed;
}

bool GridContent::removeDevice(const Device &device)
{
    bool changed = false;
    for (auto &camera : cameras) {
        if (camera && camera->device.isSameAs(device)) {
            camera.reset();
            changed = true;
        }
    }
    return changed;
}

QString SceneList::defaultName(int number)
{
    return QCoreApplication::translate("SceneList", "Szene %1").arg(number);
}

QString SceneList::freeName() const
{
    for (int number = int(scenes.size()) + 1;; ++number) {
        const QString name = defaultName(number);
        if (std::ranges::none_of(scenes, [&](const Scene &scene) { return scene.name == name; }))
            return name;
    }
}
