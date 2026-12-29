#pragma once

#include "core/Scene.h"

// Remembers the scenes: which camera is shown in which tile.
class SceneStore
{
public:
    explicit SceneStore(const QString &path = defaultPath());

    static QString defaultPath();
    QString path() const { return m_path; }

    SceneList load() const;
    bool save(const SceneList &list) const;

private:
    QString m_path;
};
