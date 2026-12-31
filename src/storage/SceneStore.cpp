#include "storage/SceneStore.h"

#include "storage/Json.h"

#include <QJsonArray>
#include <QStandardPaths>

namespace {

GridContent toContent(const QJsonObject &object)
{
    GridContent content;
    for (const GridLayout layout : {GridLayout::Single, GridLayout::Four, GridLayout::Nine,
                                    GridLayout::OnePlusFive, GridLayout::OnePlusSeven,
                                    GridLayout::Sixteen}) {
        if (object.value("layout").toInt() == int(layout))
            content.layout = layout;
    }
    const QJsonArray tiles = object.value("tiles").toArray();
    for (int i = 0; i < std::min(maxTiles, int(tiles.size())); ++i)
        content.cameras[i] = Json::toCamera(tiles.at(i).toObject());
    return content;
}

} // namespace

SceneStore::SceneStore(const QString &path) : m_path(path) {}

QString SceneStore::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
        + QStringLiteral("/grid.json");
}

SceneList SceneStore::load() const
{
    SceneList list;
    QJsonObject root;
    if (Json::read(m_path, {"scenes", "tiles"}, root) != Json::ReadResult::Ok)
        return list;
    if (!root.contains("scenes")) {
        // The first version of the file knew only a single grid.
        list.scenes.first().content = toContent(root);
        return list;
    }
    const QJsonArray scenes = root.value("scenes").toArray();
    if (scenes.isEmpty())
        return list;
    list.scenes.clear();
    for (const QJsonValue &value : scenes) {
        const QString name = value["name"].toString();
        list.scenes.append({name.isEmpty() ? list.freeName() : name, toContent(value.toObject())});
    }
    list.current = std::clamp(root.value("current").toInt(), 0, int(list.scenes.size()) - 1);
    return list;
}

bool SceneStore::save(const SceneList &list) const
{
    QJsonArray scenes;
    for (const Scene &scene : list.scenes) {
        QJsonArray tiles;
        for (const auto &camera : scene.content.cameras)
            tiles.append(camera ? QJsonValue(Json::fromCamera(*camera)) : QJsonValue());
        scenes.append(QJsonObject{{"name", scene.name},
                                  {"layout", int(scene.content.layout)},
                                  {"tiles", tiles}});
    }
    return Json::write(m_path, {{"version", 2}, {"current", list.current}, {"scenes", scenes}});
}
