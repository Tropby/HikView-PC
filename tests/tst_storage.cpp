#include "storage/DeviceStore.h"
#include "storage/SceneStore.h"
#include "storage/Settings.h"
#include "storage/Secret.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using LoadResult = DeviceStore::LoadResult;

class TestStorage : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString path() const { return m_dir.filePath("sub/devices.json"); }
    QByteArray content() const
    {
        QFile file(path());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    void write(const QByteArray &data) const
    {
        QDir().mkpath(m_dir.filePath("sub"));
        QFile file(path());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

private slots:
    void cleanup() { QDir(m_dir.filePath("sub")).removeRecursively(); }

    void encryptsText()
    {
        for (const QString &text : {QStringLiteral("geheim"), QStringLiteral("äö\"€ x"), QString()}) {
            const auto encrypted = Secret::encrypt(text);
            QVERIFY(encrypted);
            QCOMPARE(Secret::decrypt(*encrypted).value_or("?"), text);
        }
        QVERIFY(!Secret::decrypt("AAAA"));
        QVERIFY(!Secret::decrypt(""));
    }

    void savesAndLoads()
    {
        const Device camera{.serialNumber = "SERIAL-001", .host = "192.168.1.5", .httpPort = 8080,
                            .rtspPort = 8554, .title = "Hof", .name = "Mein Hof"};
        DeviceStore store(path());
        QCOMPARE(store.load(), LoadResult::Ok); // no file yet
        QVERIFY(store.save({camera, "viewer", "geheim", {{1, "Tor"}, {9, "Hof"}}}));
        QVERIFY(content().contains("viewer"));
        QVERIFY(!content().contains("geheim"));
        QVERIFY(!content().contains(QByteArray("geheim").toBase64()));

        DeviceStore other(path());
        QCOMPARE(other.load(), LoadResult::Ok);
        QCOMPARE(other.entries().size(), 1);
        const auto &entry = other.entries().first();
        QCOMPARE(entry.device.serialNumber, camera.serialNumber);
        QCOMPARE(entry.device.host, camera.host);
        QCOMPARE(entry.device.httpPort, camera.httpPort);
        QCOMPARE(entry.device.rtspPort, camera.rtspPort);
        QCOMPARE(entry.device.title, camera.title);
        QCOMPARE(entry.device.name, camera.name);
        QCOMPARE(entry.user, "viewer");
        QCOMPARE(entry.password.value_or("?"), "geheim");
        QCOMPARE(entry.channels, (QList<Channel>{{1, "Tor"}, {9, "Hof"}}));
    }

    void updatesAndRemoves()
    {
        DeviceStore store(path());
        QVERIFY(store.save({{.serialNumber = "SERIAL-001", .host = "a"}, "u", "1", {}}));
        QVERIFY(store.save({{.serialNumber = "SERIAL-002", .host = "a"}, "u", "2", {}}));
        QVERIFY(store.save({{.serialNumber = "SERIAL-001", .host = "b"}, "u", "3", {}}));
        QCOMPARE(store.entries().size(), 2);
        QVERIFY(store.remove({.serialNumber = "SERIAL-001", .host = "b"}));
        QVERIFY(store.remove({.serialNumber = "UNKNOWN-01", .host = "c"}));
        QCOMPARE(store.load(), LoadResult::Ok);
        QCOMPARE(store.entries().size(), 1);
        QCOMPARE(store.entries().first().password.value_or("?"), "2");
    }

    void keepsDamagedFileAsBackup()
    {
        write("{ broken");
        DeviceStore store(path());
        QCOMPARE(store.load(), LoadResult::Damaged);
        QVERIFY(store.save({{.host = "a"}, "u", "p", {}}));
        const auto backups = QDir(m_dir.filePath("sub")).entryList({"*.bak"});
        QCOMPARE(backups.size(), 1);
        QFile backup(m_dir.filePath("sub/" + backups.first()));
        QVERIFY(backup.open(QIODevice::ReadOnly));
        QCOMPARE(backup.readAll(), "{ broken");
    }

    void keepsDevicesWithUnreadablePassword()
    {
        write(R"({"version":1,"devices":[{"host":"a","user":"u","password":"AAAA"}]})");
        DeviceStore store(path());
        QCOMPARE(store.load(), LoadResult::PasswordsUnreadable);
        QCOMPARE(store.entries().size(), 1);
        QCOMPARE(store.entries().first().user, "u");
        QVERIFY(!store.entries().first().password);
    }

    void passwordIsOptional()
    {
        DeviceStore store(path());
        QVERIFY(store.save({{.host = "a"}, "u", {}, {}}));
        QVERIFY(!content().contains("password"));
        QCOMPARE(store.load(), LoadResult::Ok);
        QVERIFY(!store.entries().first().password);
    }

    void readsFilesWithoutChannels() // written by the first version
    {
        const QJsonObject device{{"host", "a"}, {"httpPort", 80}, {"user", "u"},
                                 {"password", *Secret::encrypt("p")}};
        write(QJsonDocument(QJsonObject{{"version", 1}, {"devices", QJsonArray{device}}}).toJson());
        DeviceStore store(path());
        QCOMPARE(store.load(), LoadResult::Ok);
        QCOMPARE(store.entries().first().password.value_or("?"), "p");
        QVERIFY(store.entries().first().channels.isEmpty());
    }

    void savesScenes()
    {
        const SceneStore store(m_dir.filePath("sub/grid.json"));
        SceneList list = store.load(); // no file yet
        QCOMPARE(list.scenes.size(), 1);
        QCOMPARE(list.scenes[0].name, "Szene 1");
        QCOMPARE(list.scenes[0].content.layout, GridLayout::Four);
        QCOMPARE(list.scenes[0].content.cameras.size(), maxTiles);

        const Camera camera{{.serialNumber = "SERIAL-001", .host = "a", .rtspPort = 555, .title = "T"}, 9, "Hof"};
        GridContent content{.layout = GridLayout::OnePlusSeven};
        content.cameras[2] = camera;
        list.scenes.append({"Nacht & Tor", content});
        list.current = 1;
        QVERIFY(store.save(list));
        const SceneList loaded = store.load();
        QCOMPARE(loaded.current, 1);
        QCOMPARE(loaded.scenes.size(), 2);
        QCOMPARE(loaded.scenes[1].name, "Nacht & Tor");
        const GridContent &again = loaded.scenes[1].content;
        QCOMPARE(again.layout, GridLayout::OnePlusSeven);
        QCOMPARE(again.cameras.size(), maxTiles);
        QVERIFY(!again.cameras[0] && again.cameras[2]);
        QVERIFY(again.cameras[2]->isSameAs(camera));
        QCOMPARE(again.cameras[2]->device.rtspPort, 555);
        QCOMPARE(again.cameras[2]->title(), "Hof (T)");
        QFile::remove(store.path());
    }

    void takesOverTheOldGrid()
    {
        write(R"({"version":1,"layout":9,"tiles":[null,{"channel":3,"name":"Tor","device":{"host":"a"}}]})");
        const SceneList list = SceneStore(path()).load();
        QCOMPARE(list.scenes.size(), 1);
        QCOMPARE(list.scenes[0].content.layout, GridLayout::Nine);
        QCOMPARE(list.scenes[0].content.cameras[1]->channel, 3);
        QVERIFY(QFile::exists(path()));
    }

    void survivesDamagedScenes()
    {
        for (const char *data : {"broken", R"({"layout":77,"tiles":[1,{"channel":1},null]})", R"({"scenes":[]})",
                                 R"({"current":9,"scenes":[5]})", R"({"current":-3,"scenes":[{"name":""}]})"}) {
            write(data);
            const SceneList list = SceneStore(path()).load();
            QCOMPARE(list.scenes.size(), 1);
            QCOMPARE(list.current, 0);
            QCOMPARE(list.scenes[0].name, "Szene 1");
            QCOMPARE(list.scenes[0].content.layout, GridLayout::Four);
            QCOMPARE(list.scenes[0].content.cameras.size(), maxTiles);
            QVERIFY(!list.scenes[0].content.cameras[1]);
            QFile::remove(path());
        }
    }

    void findsFreeSceneNames()
    {
        SceneList list;
        QCOMPARE(list.freeName(), "Szene 2");
        list.scenes = {{"Szene 3"}, {"Hof"}};
        QCOMPARE(list.freeName(), "Szene 4");
    }

    void savesSettings()
    {
        const QString file = m_dir.filePath("settings.ini");
        Settings settings = Settings::load(file);
        QVERIFY(!settings.startFullScreen && settings.showDevices && !settings.cycleScenes);
        QVERIFY(settings.keepConnected);
        QCOMPARE(settings.design, Settings::Design::System);
        QCOMPARE(settings.accent, Settings::defaultAccent());
        settings = {.design = Settings::Design::Dark, .startFullScreen = true, .showDevices = false,
                    .cycleScenes = true, .cycleInterval = 45};
        settings.keepConnected = false;
        settings.accent = "#2f6fde";
        QVERIFY(settings.save(file));
        const Settings loaded = Settings::load(file);
        QVERIFY(loaded.startFullScreen && !loaded.showDevices && loaded.cycleScenes);
        QCOMPARE(loaded.design, Settings::Design::Dark);
        QVERIFY(!loaded.keepConnected);
        QCOMPARE(loaded.accent, "#2f6fde");
        QCOMPARE(loaded.cycleInterval, 45);
        settings.cycleInterval = 0; // edited by hand
        settings.accent = "blau; }";
        QVERIFY(settings.save(file));
        QCOMPARE(Settings::load(file).cycleInterval, Settings::minimumInterval);
        QCOMPARE(Settings::load(file).accent, Settings::defaultAccent());
    }

    void tilesCoverTheArea()
    {
        for (const GridLayout layout : {GridLayout::Single, GridLayout::Four, GridLayout::Nine,
                                        GridLayout::OnePlusSeven, GridLayout::Sixteen}) {
            const QRect area(3, 5, 1003, 601);
            const auto tiles = tileAreas(layout, area);
            QCOMPARE(tiles.size(), tileCount(layout));
            int pixels = 0;
            for (int i = 0; i < tiles.size(); ++i) {
                pixels += tiles[i].width() * tiles[i].height();
                QVERIFY(area.contains(tiles[i]));
                for (int j = 0; j < i; ++j)
                    QVERIFY(!tiles[i].intersects(tiles[j]));
            }
            QCOMPARE(pixels, area.width() * area.height());
        }
    }

    void comparesDevices()
    {
        const Device full{.serialNumber = "DS-2CD2043G0-I20190715AAWRC12345678", .host = "a"};
        QVERIFY(full.isSameAs({.serialNumber = "C12345678", .host = "b"}));
        QVERIFY(Device({.serialNumber = "C12345678", .host = "b"}).isSameAs(full));
        QVERIFY(!full.isSameAs({.serialNumber = "C12345679", .host = "a"}));
        QVERIFY(!full.isSameAs({.serialNumber = "678", .host = "a"}));
        QVERIFY(full.isSameAs({.host = "A"}));
    }

    void buildsStreamAddress()
    {
        const auto source = Device{.host = "192.168.1.5", .rtspPort = 8554}.stream(12, false, {"u", "p"});
        QCOMPARE(source.url.toString(), "rtsp://192.168.1.5:8554/Streaming/Channels/1201");
        QCOMPARE(Device{.host = "a"}.stream(3, true, {}).url.path(), "/Streaming/Channels/302");
        QCOMPARE(source.user, "u");
        QCOMPARE(source.password, "p");
    }
};

QTEST_GUILESS_MAIN(TestStorage)
#include "tst_storage.moc"
