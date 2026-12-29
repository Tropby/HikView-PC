#include "FakeDevice.h"
#include "isapi/DeviceLogin.h"
#include "isapi/IsapiMessages.h"

#include <QSignalSpy>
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
        DeviceLogin login({.host = "127.0.0.1", .httpPort = port}, credentials);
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
        QTest::newRow("https") << QByteArray("302 Found\r\nLocation: https://127.0.0.1/")
                               << QByteArray() << Error::HttpsRequired;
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

    void reportsUnreachable()
    {
        quint16 port;
        {
            FakeDevice device;
            port = device.serverPort();
        }
        QCOMPARE(logIn(port, {"a", "b"}).error, Error::Unreachable);
    }
};

QTEST_GUILESS_MAIN(TestIsapi)
#include "tst_isapi.moc"
