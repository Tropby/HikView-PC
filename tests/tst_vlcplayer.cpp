#include "FakeCamera.h"
#include "player/VlcPlayer.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QWidget>

using namespace std::chrono_literals;
using State = VlcPlayer::State;
using Error = VlcPlayer::Error;

class TestVlcPlayer : public QObject
{
    Q_OBJECT

private slots:
    void retryDelayGrowsUpToTheLimit()
    {
        const VlcPlayer::Timing t;
        QCOMPARE(VlcPlayer::retryDelay(t, 1), 2s);
        QCOMPARE(VlcPlayer::retryDelay(t, 2), 4s);
        QCOMPARE(VlcPlayer::retryDelay(t, 4), 16s);
        QCOMPARE(VlcPlayer::retryDelay(t, 5), 30s);
        QCOMPARE(VlcPlayer::retryDelay(t, 1000), 30s);
    }

    void wrongPasswordIsNotRetried()
    {
        FakeCamera camera;
        QWidget host;
        VlcPlayer player(&host);
        player.setTiming({.firstRetry = 50ms});
        player.open(camera.source("viewer", "falsch"));

        QTRY_COMPARE_WITH_TIMEOUT(player.state(), State::Failed, 10'000);
        QCOMPARE(player.error(), Error::LoginRejected);
        QTest::qWait(1500);
        QCOMPARE(player.state(), State::Failed);
        qInfo() << "requests:" << camera.methods << "bad logins:" << camera.badLogins;
        QCOMPARE(camera.badLogins, 1);
    }

    void missingStreamIsReportedAndRetried()
    {
        FakeCamera camera;
        QWidget host;
        VlcPlayer player(&host);
        player.setTiming({.firstRetry = 50ms});
        player.open(camera.source("viewer", camera.password));

        QTRY_VERIFY_WITH_TIMEOUT(camera.goodLogins >= 2, 10'000);
        QCOMPARE(player.error(), Error::StreamRejected);
        QCOMPARE(camera.badLogins, 0);
        for (const QByteArray &method : std::as_const(camera.methods))
            QVERIFY2(QByteArrayList({"OPTIONS", "DESCRIBE"}).contains(method), method);
    }

    void closedPortIsReported()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto source =
            Device{.host = "127.0.0.1", .rtspPort = server.serverPort()}.stream(1, false, {});
        server.close();
        QWidget host;
        VlcPlayer player(&host);
        player.open(source);
        QTRY_COMPARE_WITH_TIMEOUT(player.error(), Error::Refused, 10'000);
        QCOMPARE(player.state(), State::Reconnecting);
    }

    void silentDeviceTimesOut()
    {
        FakeCamera camera;
        camera.silent = true;
        QWidget host;
        VlcPlayer player(&host);
        player.setTiming({.firstPicture = 1000ms});
        player.open(camera.source("viewer", "x"));
        QTRY_COMPARE_WITH_TIMEOUT(player.error(), Error::StreamRejected, 5'000);
    }

    void closeStopsRetrying()
    {
        FakeCamera camera;
        QWidget host;
        VlcPlayer player(&host);
        player.setTiming({.firstRetry = 50ms});
        player.open(camera.source("viewer", camera.password));
        QTRY_VERIFY_WITH_TIMEOUT(player.state() == State::Reconnecting, 10'000);
        player.close();
        QSignalSpy changes(&player, &VlcPlayer::stateChanged);
        QTest::qWait(500);
        QCOMPARE(player.state(), State::Idle);
        QCOMPARE(changes.count(), 0);
    }
};

QTEST_MAIN(TestVlcPlayer)
#include "tst_vlcplayer.moc"
