#include "core/Device.h"

#include <QTest>

class TestStreamSource : public QObject
{
    Q_OBJECT

private slots:
    void readsDeviceAddress()
    {
        const auto check = [](const char *text, const char *host, int port) {
            const auto device = Device::fromAddress(text);
            return device && device->host == host && device->httpPort == port
                && device->rtspPort == 554;
        };
        QVERIFY(check(" 192.168.1.64 ", "192.168.1.64", 80));
        QVERIFY(check("cam:8080", "cam", 8080));
        QVERIFY(check("http://cam:8080/doc/page", "cam", 8080));
        QVERIFY(check("[fe80::1]", "fe80::1", 80));
        QVERIFY(check("https://cam", "cam", 443));
        QVERIFY(check("https://cam:8443", "cam", 8443));
        QVERIFY(Device::fromAddress("https://cam")->https && !Device::fromAddress("cam")->https);
        for (const char *text : {"", "  ", "rtsp://cam", "192.168 .1.64", "cam:abc",
                                 "cam:0", "http://"})
            QVERIFY2(!Device::fromAddress(text), text);
    }

    void numbersChannels()
    {
        QCOMPARE(StreamSource::channelPath(1, false), "/Streaming/Channels/101");
        QCOMPARE(StreamSource::channelPath(2, true), "/Streaming/Channels/202");
        QCOMPARE(StreamSource::channelPath(16, false), "/Streaming/Channels/1601");
    }
};

QTEST_APPLESS_MAIN(TestStreamSource)
#include "tst_streamsource.moc"
