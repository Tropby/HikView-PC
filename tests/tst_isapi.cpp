#include "FakeDevice.h"
#include "TestCertificates.h"
#include "isapi/RecordingSearch.h"
#include "isapi/DeviceLogin.h"
#include "isapi/IsapiMessages.h"
#include "isapi/MotionWatch.h"
#include "isapi/ProgramStreamFilter.h"
#include "isapi/RecordingDownload.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using Error = DeviceLogin::Error;

namespace {

QByteArray stream(int id, const QByteArray &input, const QByteArray &name = {})
{
    return "<StreamingChannel><id>" + QByteArray::number(id) + "</id><channelName>" + name
        + "</channelName><enabled>true</enabled><Video><enabled>true</enabled>" + input
        + "</Video></StreamingChannel>";
}
QByteArray analog(int id) { return "<videoInputChannelID>" + QByteArray::number(id) + "</videoInputChannelID>"; }
QByteArray ip(int id) { return "<dynVideoInputChannelID>" + QByteArray::number(id) + "</dynVideoInputChannelID>"; }
QByteArray proxy(int id, const QByteArray &name)
{
    return "<InputProxyChannel><id>" + QByteArray::number(id) + "</id><name>" + name
        + "</name><sourceInputPortDescriptor><id>99</id><name>x</name></sourceInputPortDescriptor>"
          "</InputProxyChannel>";
}
QByteArray input(int id, const QByteArray &name, const QByteArray &resolution = "1080P25")
{
    return "<VideoInputChannel><id>" + QByteArray::number(id) + "</id><inputPort>1</inputPort><name>"
        + name + "</name><resDesc>" + resolution + "</resDesc></VideoInputChannel>";
}
QByteArray list(const QByteArray &content) { return "<List xmlns=\"urn:x\">" + content + "</List>"; }

} // namespace

class TestIsapi : public QObject
{
    Q_OBJECT

    static DeviceLogin::Result logIn(quint16 port, const Credentials &credentials)
    {
        return logIn(Device{.host = "127.0.0.1", .httpPort = port}, credentials);
    }
    static DeviceLogin::Result logIn(const Device &device, const Credentials &credentials)
    {
        DeviceLogin login(device, credentials);
        DeviceLogin::Result result;
        bool done = false;
        connect(&login, &DeviceLogin::finished, &login, [&](const DeviceLogin::Result &r) {
            result = r;
            done = true;
        });
        login.start();
        if (!QTest::qWaitFor([&] { return done; }, 10'000))
            qFatal("login did not finish");
        return result;
    }

private slots:
    void readsCamera()
    {
        const auto channels = IsapiMessages::channels(
            {.proxyChannels = {}, .proxyStatus = {}, .videoInputs = list(input(1, "Einfahrt")),
             .streams = list(stream(101, analog(1)) + stream(102, analog(1)) + stream(103, analog(1)))});
        QCOMPARE(channels, (QList<Channel>{{1, "Einfahrt", true}}));
    }

    void readsNvr()
    {
        const auto channels = IsapiMessages::channels(
            {.proxyChannels = list(proxy(1, "Tor") + proxy(3, "Hof")),
             .proxyStatus = list("<InputProxyChannelStatus><id>1</id><online>true</online>"
                                 "</InputProxyChannelStatus><InputProxyChannelStatus><id>3</id>"
                                 "<online>false</online></InputProxyChannelStatus>"),
             .videoInputs = {},
             .streams = list(stream(101, ip(1)) + stream(102, ip(1)) + stream(201, ip(2))
                             + stream(301, {}))}); // slot 2 is unused
        QCOMPARE(channels, (QList<Channel>{{1, "Tor", true}, {3, "Hof", false}}));
    }

    void readsHybridRecorder()
    {
        const auto channels = IsapiMessages::channels(
            {.proxyChannels = list(proxy(1, "IP 1")), .proxyStatus = {},
             .videoInputs = list(input(1, "Analog 1") + input(2, "Analog 2", "NO VIDEO")),
             .streams = list(stream(101, analog(1)) + stream(201, analog(2)) + stream(901, ip(1)))});
        QCOMPARE(channels, (QList<Channel>{{1, "Analog 1", true}, {2, "Analog 2", false},
                                           {9, "IP 1", true}}));
    }

    void copesWithMissingDocuments()
    {
        QCOMPARE(IsapiMessages::channels({.proxyChannels = list(proxy(2, "Tor")), .proxyStatus = {},
                                          .videoInputs = {}, .streams = {}}),
                 (QList<Channel>{{2, "Tor", true}}));
        QCOMPARE(IsapiMessages::channels({.proxyChannels = {}, .proxyStatus = {}, .videoInputs = {},
                                          .streams = list(stream(101, analog(1), "Kamera"))}),
                 (QList<Channel>{{1, "Kamera", true}}));
        QVERIFY(IsapiMessages::channels({}).isEmpty());
        QVERIFY(IsapiMessages::channels({.proxyChannels = "<html>", .proxyStatus = "x",
                                         .videoInputs = "\xff", .streams = "<a><id>1"}).isEmpty());
    }

    void logsInAndOnlyReads()
    {
        FakeDevice device;
        device.documents = {{"/ISAPI/System/deviceInfo", device.info()},
                            {"/ISAPI/Streaming/channels", list(stream(101, analog(1)))},
                            {"/ISAPI/System/Video/inputs/channels", list(input(1, "Hof"))}};
        const auto result = logIn(device.serverPort(), {device.user, device.password});
        QCOMPARE(result.error, Error::None);
        QCOMPARE(result.name, "Hof & Garten");
        QCOMPARE(result.model, "DS-TEST");
        QCOMPARE(result.serialNumber, "DS-TEST20200101AAWR123456789");
        QCOMPARE(result.channels, (QList<Channel>{{1, "Hof", true}}));
        QCOMPARE(device.badLogins, 0);
        QCOMPARE(device.requests, QStringList({"GET /ISAPI/System/deviceInfo",
                                               "GET /ISAPI/Streaming/channels",
                                               "GET /ISAPI/System/Video/inputs/channels",
                                               "GET /ISAPI/ContentMgmt/InputProxy/channels",
                                               "GET /ISAPI/ContentMgmt/InputProxy/channels/status"}));
    }

    void wrongPasswordIsSentOnce()
    {
        FakeDevice device;
        device.rejection = "<userCheck><statusValue>401</statusValue><lockStatus>unlock</lockStatus>"
                           "<retryLoginTime>4</retryLoginTime></userCheck>";
        const auto result = logIn(device.serverPort(), {device.user, "falsch"});
        QCOMPARE(result.error, Error::LoginRejected);
        QCOMPARE(result.attemptsLeft, 4);
        QCOMPARE(device.badLogins, 1);
        QVERIFY(device.requests.isEmpty());
    }

    void reportsLockedAccount()
    {
        FakeDevice device;
        device.rejection = "<userCheck><lockStatus>lock</lockStatus><unlockTime>1790</unlockTime>"
                           "</userCheck>";
        const auto result = logIn(device.serverPort(), {device.user, device.password + "x"});
        QCOMPARE(result.error, Error::AccountLocked);
        QCOMPARE(result.lockedSeconds, 1790);
    }

    void restrictedAccountIsNoError()
    {
        FakeDevice device;
        for (const char *path : {"/ISAPI/System/deviceInfo", "/ISAPI/Streaming/channels",
                                 "/ISAPI/System/Video/inputs/channels"})
            device.statuses.insert(path, "403 Forbidden");
        const auto result = logIn(device.serverPort(), {device.user, device.password});
        QCOMPARE(result.error, Error::None);
        QVERIFY(result.channels.isEmpty());
    }

    void reportsOtherProblems_data()
    {
        QTest::addColumn<QByteArray>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<Error>("error");
        QTest::newRow("404") << QByteArray("404 Not Found") << QByteArray() << Error::NotHikvision;
        QTest::newRow("500") << QByteArray("500 Oops") << QByteArray() << Error::UnexpectedReply;
        QTest::newRow("router") << QByteArray("200 OK") << QByteArray("<html/>") << Error::NotHikvision;
        QTest::newRow("https") << QByteArray("302 Found\r\nLocation: https://127.0.0.2/")
                               << QByteArray() << Error::HttpsElsewhere;
    }

    void reportsOtherProblems()
    {
        QFETCH(QByteArray, status);
        QFETCH(QByteArray, body);
        FakeDevice device;
        device.statuses.insert("/ISAPI/System/deviceInfo", status);
        device.documents.insert("/ISAPI/System/deviceInfo", body);
        QTEST(logIn(device.serverPort(), {device.user, device.password}).error, "error");
    }

    void httpsNeedsAConfirmedCertificate()
    {
        FakeDevice plain, secure;
        secure.encryption = TestCertificates::configuration();
        const QString path = "/ISAPI/System/deviceInfo";
        secure.documents[path] = FakeDevice::info();
        plain.documents[path] = "moved";
        plain.statuses[path] = "302 Found\r\nLocation: https://127.0.0.1:"
            + QByteArray::number(secure.serverPort()) + path.toLatin1();
        Device device{.host = "127.0.0.1", .httpPort = plain.serverPort()};
        const auto run = [&] { return logIn(device, {secure.user, secure.password}); };
        auto result = run();
        QCOMPARE(result.error, Error::UntrustedCertificate);
        QVERIFY(secure.requests.isEmpty());
        QVERIFY(result.device.https);
        QCOMPARE(result.device.httpPort, secure.serverPort());
        QCOMPARE(result.certificate, TestCertificates::configuration().localCertificate()
                                         .digest(QCryptographicHash::Sha256).toHex());

        device = result.device;
        device.certificate = result.certificate;
        result = run();
        QCOMPARE(result.error, Error::None);
        QCOMPARE(result.model, "DS-TEST");
        QCOMPARE(secure.badLogins, 0);

        // Somebody else answers.
        const auto requests = secure.requests.size();
        secure.encryption = TestCertificates::configuration(true);
        result = run();
        QCOMPARE(result.error, Error::ChangedCertificate);
        QVERIFY(result.certificate != device.certificate);
        QCOMPARE(secure.requests.size(), requests);
        const QDateTime day = Recordings::parseTime("2026-12-28T00:00:00Z");
        RecordingSearch search(device, {secure.user, secure.password}, 1, day, day.addDays(1));
        QSignalSpy finished(&search, &RecordingSearch::finished);
        search.start();
        QVERIFY(finished.wait(10'000));
        QCOMPARE(finished.first().first().value<RecordingSearch::Error>(), RecordingSearch::Error::Untrusted);
        QCOMPARE(secure.requests.size(), requests);
    }

    void reportsUnreachable()
    {
        quint16 port;
        {
            FakeDevice device;
            port = device.serverPort();
        }
        QCOMPARE(logIn(port, {"a", "b"}).error, Error::Unreachable);
    }

    void recordingsBecomePlayable()
    {
        const QByteArray first = FakeDevice::programStream(4, 1000);
        const QByteArray second = FakeDevice::programStream(4, 5); // the clock starts anew
        ProgramStreamFilter whole;
        QByteArray result = whole.add(first);
        whole.nextPiece();
        result += whole.add(second);
        QVERIFY(whole.isUsable());
        QVERIFY(qAbs(whole.covered().count() - 8000) <= 40);
        QVERIFY(result.startsWith(QByteArray("\0\0\1\xBA", 4))); // without the manufacturer's header
        // 0x80 means 32124, as uncompressed sound with the high byte first
        QVERIFY(result.contains(QByteArray("\x30\x80\x7D\x7C\x7D\x7C", 6)));
        QVERIFY(!result.contains(QByteArray("\0\0\1\xC0", 4)));

        // It must not matter how the network cuts the data.
        ProgramStreamFilter pieces;
        QByteArray same;
        for (const char byte : first)
            same += pieces.add(QByteArrayView(&byte, 1));
        pieces.nextPiece();
        for (qsizetype i = 0; i < second.size(); i += 333)
            same += pieces.add(QByteArrayView(second).sliced(i, std::min<qsizetype>(333, second.size() - i)));
        QCOMPARE(same.size(), result.size());
        QVERIFY(same == result);
    }

    void readsAlertsInAnyPieces()
    {
        const QByteArray data = FakeDevice::alert(3, "VMD") + FakeDevice::alert(1, "videoloss", false)
            + "--boundary\r\nContent-Type: image/jpeg\r\n\r\n\xff\xd8<Event<\0\xff\r\n"
            + FakeDevice::alert(7, "linedetection", true, "dynChannelID");
        for (const int size : {1, 7, 100, 10000}) {
            AlertReader reader;
            QStringList found;
            for (qsizetype i = 0; i < data.size(); i += size) {
                for (const auto &alert : reader.read(data.mid(i, size)))
                    found << QString::number(alert.channel) + (alert.isMotion() ? " motion" : " other")
                            + (alert.active ? " on" : " off");
            }
            QCOMPARE(found, QStringList({"3 motion on", "1 other off", "7 motion on"}));
        }
    }

    void tellsWhichCameraSeesMotion()
    {
        MotionWatch::holdTime = 400;
        MotionWatch::retryTime = 50;
        const QString path = "/ISAPI/Event/notification/alertStream";
        FakeDevice web;
        web.documents[path] = "\r\n";
        const Device device{.serialNumber = "S", .host = "127.0.0.1", .httpPort = web.serverPort()};
        QString password = web.password;
        MotionWatch watch([&](const Device &) { return MotionWatch::Access{device, {web.user, password}}; });
        QSignalSpy changed(&watch, &MotionWatch::changed);
        const auto moving = [&](int channel) { return watch.isMoving({device, channel}); };
        watch.setDevices({device});
        QTRY_COMPARE(web.listeners.size(), 1);
        web.sendToListeners(FakeDevice::alert(1, "videoloss", false) + FakeDevice::alert(2, "VMD", false)
                            + FakeDevice::alert(2, "diskfull") + FakeDevice::alert(3, "VMD"));
        QTRY_VERIFY(moving(3));
        QVERIFY(!moving(1) && !moving(2));
        QCOMPARE(changed.size(), 1);
        for (int i = 0; i < 4; ++i) { // lasts as long as it is repeated
            QTest::qWait(150);
            QVERIFY(moving(3));
            web.sendToListeners(FakeDevice::alert(3, "VMD"));
        }
        QTRY_VERIFY(!moving(3));
        QCOMPARE(changed.size(), 2);

        web.listeners.first()->disconnectFromHost(); // comes back by itself
        QTRY_COMPARE(web.listeners.size(), 2);
        watch.setDevices({device}); // nothing new
        web.sendToListeners(FakeDevice::alert(1, "VMD"));
        QTRY_VERIFY(moving(1));
        watch.setDevices({});
        QVERIFY(!moving(1));
        QTRY_VERIFY(!web.listeners.last() || web.listeners.last()->state() != QAbstractSocket::ConnectedState);
        for (const QString &request : std::as_const(web.requests))
            QCOMPARE(request, "GET " + path); // listening changes nothing

        // A refused login is not tried again, it could lock the account.
        password = "wrong";
        watch.setDevices({device});
        QTRY_COMPARE(web.badLogins, 1);
        QTest::qWait(300);
        QCOMPARE(web.badLogins, 1);
        MotionWatch::holdTime = 5000;
        MotionWatch::retryTime = 10000;
    }

    void downloadsPeriod()
    {
        FakeDevice device;
        // Stops at the end of a file and has to be asked for the rest.
        device.answers = {FakeDevice::programStream(40), FakeDevice::programStream(20, 700)};
        device.postOnly = true;
        device.answers.prepend("<ResponseStatus/>");
        double progress = 0;
        QCOMPARE(download(device, device.password, QString(), &progress), RecordingDownload::Error::None);
        QCOMPARE(progress, 1.0);
        const QString path = " /ISAPI/ContentMgmt/download";
        QCOMPARE(device.requests, QStringList({"GET" + path, "POST" + path, "POST" + path}));
        QVERIFY(device.contents.at(1).contains(
            "<playbackURI>rtsp://127.0.0.1/Streaming/tracks/201/?starttime=20261228T080000Z&amp;"
            "endtime=20261228T080100Z</playbackURI>"));
        QVERIFY(device.contents.at(2).contains("starttime=20261228T080040Z"));
        QVERIFY(!device.contents.at(1).contains(device.password.toUtf8()));
    }

    void refusesUnusableDownloads()
    {
        using DownloadError = RecordingDownload::Error;
        FakeDevice device;
        QCOMPARE(download(device, "falsch"), DownloadError::LoginRejected);
        QCOMPARE(device.badLogins, 1);
        QCOMPARE(download(device, device.password), DownloadError::NotOffered); // 404
        device.answers = {QByteArray(100'000, 'x')};
        QCOMPARE(download(device, device.password), DownloadError::NotOffered);
        device.answers = {FakeDevice::programStream(200)}; // far more than asked for
        QCOMPARE(download(device, device.password), DownloadError::NotOffered);
        // The whole file instead of the wanted minute from its middle
        const QByteArray file = FakeDevice::programStream(60);
        const QString address = "rtsp://10.0.0.9/Streaming/tracks/201/?starttime=20261228T074500Z"
                                "&endtime=20261228T081000Z&name=ch01_08&size="
            + QString::number(file.size());
        const QString nameless = QString(address).remove("&name=ch01_08");
        device.answers = {file};
        QCOMPARE(download(device, device.password, nameless), DownloadError::NotOffered);
        device.answers = {file};
        QCOMPARE(download(device, device.password, address + "000"), DownloadError::None);
        QVERIFY(device.contents.last().contains("rtsp://10.0.0.9/Streaming/tracks/201/?starttime"));
        QVERIFY(!device.contents.last().contains("name="));
    }

    // As recorders do that refuse periods: "isSupportDownloadbyTime false"
    void cutsWholeFiles()
    {
        FakeDevice device;
        const auto recording = [](const char *start, const char *end, const char *name) {
            const auto digits = [](const char *time) {
                return QString("20261228T" + QString(time).remove(u':') + "Z");
            };
            const auto at = [](const char *time) {
                return Recordings::parseTime("2026-12-28T" + QString(time) + "Z");
            };
            return Recording{at(start), at(end), false,
                             "rtsp://10.0.0.9/Streaming/tracks/201/?starttime=" + digits(start)
                                 + "&endtime=" + digits(end) + "&name=" + name + "&size=77"};
        };
        // The last one overlaps and has nothing new, the first one is not needed.
        const QList<Recording> recordings{recording("07:00:00", "07:59:00", "no"),
                                          recording("07:59:00", "08:00:40", "one"),
                                          recording("08:00:40", "08:02:00", "two"),
                                          recording("08:00:50", "08:01:30", "three")};
        const QByteArray first = FakeDevice::programStream(100, 300);
        const QByteArray second = FakeDevice::programStream(80, 5);
        device.answers = {"<ResponseStatus/>", first, second};
        device.statuses["/ISAPI/ContentMgmt/download"] = "200 OK";
        double progress = 0;
        QByteArray result;
        QCOMPARE(download(device, device.password, recordings, &progress, &result),
                 RecordingDownload::Error::None);
        QCOMPARE(progress, 1.0);
        QVERIFY(device.contents.last().contains("name=two"));
        QCOMPARE(device.contents.size(), 3);
        ProgramStreamFilter again;
        again.add(result);
        QVERIFY2(qAbs(again.covered().count() - 60'000) <= 200, qPrintable(QString::number(again.covered().count())));

        // The same whatever the network makes of it
        const auto cut = [&](qsizetype size) {
            ProgramStreamFilter filter;
            filter.nextPiece(std::chrono::seconds(60), std::chrono::seconds(70));
            QByteArray part;
            for (qsizetype i = 0; i < first.size(); i += size)
                part += filter.add(QByteArrayView(first).sliced(i, std::min(size, first.size() - i)));
            return filter.isPastEnd() ? part : QByteArray();
        };
        const QByteArray part = cut(first.size());
        QVERIFY(part.size() > 1000);
        QVERIFY(cut(1) == part);
        QVERIFY(cut(777) == part);
    }

private:
    static RecordingDownload::Error download(FakeDevice &device, const QString &password,
                                             const QString &example = {}, double *progress = nullptr)
    {
        const QDateTime from = Recordings::parseTime("2026-12-28T08:00:00Z");
        return download(device, password, QList{Recording{from, from.addSecs(60), false, example}}, progress);
    }

    // One minute of channel 2
    static RecordingDownload::Error download(FakeDevice &device, const QString &password,
                                             const QList<Recording> &recordings, double *progress,
                                             QByteArray *result = nullptr)
    {
        QTemporaryDir folder;
        const QDateTime from = Recordings::parseTime("2026-12-28T08:00:00Z");
        RecordingDownload download({.host = "127.0.0.1", .httpPort = device.serverPort()},
                                   {device.user, password}, 2, from, from.addSecs(60), recordings,
                                   folder.filePath("x"));
        QSignalSpy finished(&download, &RecordingDownload::finished);
        download.start();
        if (finished.isEmpty() && !finished.wait(10'000))
            qFatal("download did not finish");
        if (progress)
            *progress = download.progress();
        if (QFile file(folder.filePath("x")); result && file.open(QIODevice::ReadOnly))
            *result = file.readAll();
        return finished.first().first().value<RecordingDownload::Error>();
    }
};

QTEST_GUILESS_MAIN(TestIsapi)
#include "tst_isapi.moc"
