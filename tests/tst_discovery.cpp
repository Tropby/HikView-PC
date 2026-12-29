#include "discovery/DiscoveryMessages.h"
#include "discovery/DiscoveryService.h"

#include <QNetworkDatagram>
#include <QSignalSpy>
#include <QTest>
#include <QUdpSocket>

using namespace std::chrono_literals;

namespace {

const QHostAddress cameraIp(QStringLiteral("192.168.1.9"));

QByteArray sadpReply(const QByteArray &ip, const QByteArray &mac, const QByteArray &extra = {},
                     const QByteArray &serial = "SN1")
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<ProbeMatch><Uuid>X</Uuid>"
           "<Types>inquiry</Types><DeviceType>1</DeviceType>"
           "<DeviceDescription>DS-2CD2143G0-I</DeviceDescription><DeviceSN>" + serial + "</DeviceSN>"
           "<HttpPort>8080</HttpPort><MAC>" + mac + "</MAC><IPv4Address>" + ip
        + "</IPv4Address>" + extra + "</ProbeMatch>\r\n";
}

QByteArray onvifReply(const QByteArray &xaddrs, const QByteArray &scopes)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><env:Envelope xmlns:env=\"urn:e\" "
           "xmlns:d=\"urn:d\"><env:Header/><env:Body><d:ProbeMatches><d:ProbeMatch>"
           "<d:Types>dn:NetworkVideoTransmitter</d:Types><d:Scopes>" + scopes
        + "</d:Scopes><d:XAddrs>" + xaddrs
        + "</d:XAddrs></d:ProbeMatch></d:ProbeMatches></env:Body></env:Envelope>";
}

const QByteArray hikScopes = "onvif://www.onvif.org/type/video_encoder\n "
                             "onvif://www.onvif.org/name/HIKVISION%20DS-7608 "
                             "onvif://www.onvif.org/hardware/DS-7608NI-K2";

} // namespace

class TestDiscovery : public QObject
{
    Q_OBJECT

private slots:
    void readsSadpReply()
    {
        const auto d = DiscoveryMessages::parseReply(
            sadpReply("192.168.1.64", "AA:BB:cc:00:11:22"), cameraIp);
        QVERIFY(d);
        QCOMPARE(d->address, QHostAddress("192.168.1.64"));
        QCOMPARE(d->httpPort, 8080);
        QCOMPARE(d->model, "DS-2CD2143G0-I");
        QCOMPARE(d->serialNumber, "SN1");
        QCOMPARE(d->mac, "aa-bb-cc-00-11-22");
        QVERIFY(d->activated);
        QVERIFY(d->hikvision);
    }

    void readsActivationState()
    {
        const auto d = DiscoveryMessages::parseReply(
            sadpReply("192.168.1.64", "a", "<Activated>false</Activated>"), cameraIp);
        QVERIFY(d && !d->activated);
    }

    void usesSenderIfAddressIsMissing()
    {
        for (const char *ip : {"", "0.0.0.0", "garbage"}) {
            const auto d = DiscoveryMessages::parseReply(sadpReply(ip, "a"), cameraIp);
            QVERIFY(d);
            QCOMPARE(d->address, cameraIp);
        }
    }

    void toleratesPadding()
    {
        const QByteArray padded = sadpReply("192.168.1.64", "a") + QByteArray(8, '\0');
        QVERIFY(DiscoveryMessages::parseReply(padded, cameraIp));
    }

    void readsOnvifReply()
    {
        const auto d = DiscoveryMessages::parseReply(
            onvifReply("http://[fe80::1]/onvif http://192.168.254.1/onvif "
                       "http://192.168.1.9:8000/onvif", hikScopes),
            QHostAddress("::ffff:192.168.1.9"));
        QVERIFY(d);
        QCOMPARE(d->address, cameraIp);
        QCOMPARE(d->httpPort, 8000);
        QCOMPARE(d->name, "HIKVISION DS-7608");
        QCOMPARE(d->model, "DS-7608NI-K2");
        QVERIFY(d->hikvision);
    }

    void recognizesOtherVendors()
    {
        const auto d = DiscoveryMessages::parseReply(
            onvifReply("http://192.168.1.9/", "onvif://www.onvif.org/hardware/IPC-HDW"), cameraIp);
        QVERIFY(d && !d->hikvision);
    }

    void ignoresEverythingElse()
    {
        for (const QByteArray &data :
             {QByteArray(), QByteArray("hello"), QByteArray("<a/>"), QByteArray(2000, '\xff'),
              DiscoveryMessages::sadpInquiry(), DiscoveryMessages::onvifProbe()})
            QVERIFY(!DiscoveryMessages::parseReply(data, cameraIp));
    }

    void mergesAnswersOfTheSameDevice()
    {
        const auto sadp = *DiscoveryMessages::parseReply(sadpReply("192.168.1.9", "a"), cameraIp);
        const auto onvif =
            *DiscoveryMessages::parseReply(onvifReply("http://192.168.1.9/", hikScopes), cameraIp);
        for (const auto &order : {QList{sadp, onvif}, QList{onvif, sadp, onvif}}) {
            QList<DiscoveredDevice> devices;
            for (const auto &device : order)
                mergeDevice(devices, device);
            QCOMPARE(devices.size(), 1);
            QCOMPARE(devices[0].model, "DS-2CD2143G0-I");
            QCOMPARE(devices[0].name, "HIKVISION DS-7608");
            QCOMPARE(devices[0].mac, "a");
        }
    }

    void keepsDevicesWithTheSameAddressApartAndSorts()
    {
        QList<DiscoveredDevice> devices;
        const std::pair<const char *, const char *> replies[] = {
            {"192.168.1.100", "a"}, {"192.168.1.64", "b"}, {"192.168.1.64", "c"}};
        for (const auto &[ip, mac] : replies)
            mergeDevice(devices, *DiscoveryMessages::parseReply(sadpReply(ip, mac, {}, mac), cameraIp));
        QCOMPARE(devices.size(), 3);
        QCOMPARE(devices.last().mac, "a");
    }

    void showsDeviceWithCableAndWifiOnce()
    {
        const std::pair<const char *, const char *> replies[] = {
            {"192.168.1.63", "a"}, {"192.168.1.36", "b"}, {"192.168.1.36", "c"}, {"192.168.1.63", "a"}};
        QList<DiscoveredDevice> devices;
        for (const auto &[ip, mac] : replies)
            mergeDevice(devices, *DiscoveryMessages::parseReply(sadpReply(ip, mac), cameraIp));
        QCOMPARE(devices.size(), 1);
        QCOMPARE(devices[0].address, QHostAddress("192.168.1.36"));
        QCOMPARE(devices[0].otherAddresses, QList{QHostAddress("192.168.1.63")});
    }

    void recognizesDevicesWithoutVideo()
    {
        const auto hasVideo = [](const QByteArray &extra) {
            return DiscoveryMessages::parseReply(sadpReply("192.168.1.9", "a", extra), cameraIp)->hasVideo;
        };
        const QByteArray analog0 = "<AnalogChannelNum>0</AnalogChannelNum>";
        QVERIFY(hasVideo({}));
        QVERIFY(hasVideo(analog0 + "<DigitalChannelNum>1</DigitalChannelNum>"));
        QVERIFY(!hasVideo(analog0 + "<DigitalChannelNum>0</DigitalChannelNum>"));
    }

    void ignoresOtherNetworkDevices()
    {
        QByteArray nas = onvifReply("http://NAS:5357/x", {});
        nas.replace("dn:NetworkVideoTransmitter", "wsdp:Device pub:Computer");
        QVERIFY(!DiscoveryMessages::parseReply(nas, cameraIp));
    }

    // The whole search against a simulated device, also checking that nothing but the two
    // search requests is ever sent.
    void findsDeviceAndOnlySendsSearchRequests()
    {
        QUdpSocket sadp, onvif;
        QVERIFY(sadp.bind(QHostAddress::LocalHost));
        QVERIFY(onvif.bind(QHostAddress::LocalHost));
        int requests = 0;
        const auto serve = [&](QUdpSocket &socket, const QByteArray &marker, const QByteArray &reply) {
            connect(&socket, &QUdpSocket::readyRead, this, [&, marker, reply] {
                while (socket.hasPendingDatagrams()) {
                    const auto datagram = socket.receiveDatagram();
                    QVERIFY2(datagram.data().contains(marker), datagram.data());
                    ++requests;
                    socket.writeDatagram(datagram.makeReply(reply));
                }
            });
        };
        serve(sadp, "<Types>inquiry</Types></Probe>", sadpReply("192.168.1.9", "a"));
        serve(onvif, "<d:Probe><d:Types>n:NetworkVideoTransmitter</d:Types></d:Probe>",
              onvifReply("http://192.168.1.9/", hikScopes));

        DiscoveryService service({.group = QHostAddress(QHostAddress::LocalHost),
                                  .sadpPort = sadp.localPort(),
                                  .onvifPort = onvif.localPort(),
                                  .probeInterval = 50ms,
                                  .duration = 500ms,
                                  .loopbackOnly = true});
        QSignalSpy finished(&service, &DiscoveryService::finished);
        for (int round = 1; round <= 2; ++round) {
            service.start();
            service.start(); // no effect while running
            QVERIFY(service.isRunning());
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), round, 5'000);
            QVERIFY(!service.isRunning());
            QCOMPARE(requests, round * 6);
            QCOMPARE(service.devices().size(), 1);
        }
    }
};

QTEST_GUILESS_MAIN(TestDiscovery)
#include "tst_discovery.moc"
