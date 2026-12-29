#include "FakeDevice.h"
#include "ui/PtzPanel.h"

#include <QPointer>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

using Error = PtzControl::Error;

namespace {

const QString nativePath = "/ISAPI/PTZCtrl/channels";
const QString proxyPath = "/ISAPI/ContentMgmt/PTZCtrlProxy/channels";

QByteArray channel(int id, int input, const QByteArray &support)
{
    return "<PTZChannel><id>" + QByteArray::number(id) + "</id><videoInputID>"
        + QByteArray::number(input) + "</videoInputID>" + support + "</PTZChannel>";
}
QByteArray list(const QByteArray &channels) { return "<PTZChannelList>" + channels + "</PTZChannelList>"; }
QByteArray range(const QByteArray &space, const QByteArray &axis, int most)
{
    const QByteArray number = QByteArray::number(most);
    return '<' + space + "><" + axis + "Range><Min>-" + number + "</Min><Max>" + number + "</Max></"
        + axis + "Range></" + space + '>';
}
QByteArray capabilities(int panTilt, int zoom)
{
    return "<PTZChanelCap>" + range("ContinuousPanTiltSpace", "X", panTilt)
        + range("ContinuousZoomSpace", "Z", zoom) + "</PTZChanelCap>";
}

} // namespace

class TestPtz : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_web = std::make_unique<FakeDevice>();
        m_login = Credentials{m_web->user, m_web->password};
        m_device = {.serialNumber = "SERIAL-001", .host = "127.0.0.1", .httpPort = m_web->serverPort()};
    }

    void findsOutWhatTheCameraCan_data()
    {
        QTest::addColumn<QByteArray>("channels");
        QTest::addColumn<QByteArray>("native");
        QTest::addColumn<QByteArray>("proxy");
        QTest::addColumn<bool>("panTilt");
        QTest::addColumn<bool>("zoom");
        const QByteArray yes = "<panSupport>true</panSupport><tiltSupport>true</tiltSupport><zoomSupport>true</zoomSupport>";
        const QByteArray onlyZoom = "<panSupport>false</panSupport><tiltSupport>false</tiltSupport><zoomSupport>true</zoomSupport>";
        const QByteArray no = "<panSupport>false</panSupport><tiltSupport>false</tiltSupport><zoomSupport>false</zoomSupport>";
        QTest::newRow("dome") << list(channel(1, 1, yes)) << QByteArray() << QByteArray() << true << true;
        QTest::newRow("motor zoom") << list(channel(1, 1, onlyZoom)) << QByteArray() << QByteArray() << false << true;
        QTest::newRow("says no") << list(channel(1, 1, no)) << capabilities(100, 100) << QByteArray() << false << false;
        QTest::newRow("less detailed") << list(channel(1, 1, {})) << capabilities(100, 0) << QByteArray() << true << false;
        QTest::newRow("behind a recorder") << QByteArray() << QByteArray() << capabilities(100, 100) << true << true;
        QTest::newRow("recorder calls it fixed") << list(channel(1, 1, no)) << QByteArray() << capabilities(100, 100) << true << true;
        QTest::newRow("recorder without details") << QByteArray() << QByteArray() << QByteArray("<PTZChanelCap><maxPresetNum>255</maxPresetNum></PTZChanelCap>") << true << true;
        QTest::newRow("recorder without movement") << QByteArray() << QByteArray() << capabilities(0, 0) << false << false;
        QTest::newRow("only native capabilities") << QByteArray() << capabilities(100, 100) << QByteArray() << true << true;
        QTest::newRow("other channel") << list(channel(1, 7, yes)) << QByteArray() << QByteArray() << false << false;
        QTest::newRow("fixed camera") << list({}) << QByteArray() << QByteArray() << false << false;
    }
    void findsOutWhatTheCameraCan()
    {
        QFETCH(QByteArray, channels);
        QFETCH(QByteArray, native);
        QFETCH(QByteArray, proxy);
        m_web->documents = {{nativePath, channels}, {nativePath + "/1/capabilities", native},
                            {proxyPath + "/1/capabilities", proxy}};
        PtzControl control(m_device, m_login, 1);
        QSignalSpy probed(&control, &PtzControl::probed);
        control.probe();
        QVERIFY(probed.wait());
        QCOMPARE(probed.first().first().value<Error>(), Error::None);
        QTEST(control.support().panTilt, "panTilt");
        QTEST(control.support().zoom, "zoom");
        for (const QString &request : m_web->requests)
            QVERIFY(request.startsWith("GET ")); // asking moves nothing
    }

    void hybridRecorderCountsNetworkCamerasSeparately()
    {
        m_web->documents = {
            {"/ISAPI/Streaming/channels/901", "<StreamingChannel><id>901</id><Video><dynVideoInputChannelID>1</dynVideoInputChannelID></Video></StreamingChannel>"},
            {proxyPath + "/1/capabilities", capabilities(100, 100)},
            {proxyPath + "/1/continuous", "<ResponseStatus/>"}};
        PtzControl control(m_device, m_login, 9);
        QSignalSpy probed(&control, &PtzControl::probed);
        control.probe();
        QVERIFY(probed.wait());
        QVERIFY(control.support().any());
        control.move({.pan = 10});
        QTRY_VERIFY(!control.isBusy());
        QCOMPARE(m_web->requests.last(), "PUT " + proxyPath + "/1/continuous");
    }

    // A no after an unanswered question must not be remembered.
    void busyRecorderIsAskedAgain()
    {
        m_web->documents[nativePath] = list({});
        m_web->statuses[proxyPath + "/1/capabilities"] = "503 Service Unavailable";
        PtzControl control(m_device, m_login, 1);
        QSignalSpy probed(&control, &PtzControl::probed);
        control.probe();
        QVERIFY(probed.wait());
        QCOMPARE(probed.first().first().value<Error>(), Error::Unreachable);
        // A single refused document does not mean that the login is wrong.
        m_web->statuses[proxyPath + "/1/capabilities"] = "401 Unauthorized";
        control.probe();
        QVERIFY(probed.wait());
        QCOMPARE(probed.last().first().value<Error>(), Error::None);
    }

    void stopIsNeverLost()
    {
        const QString path = nativePath + "/1/continuous";
        m_web->documents[path] = "<ResponseStatus/>";
        PtzControl control(m_device, m_login, 1);
        control.move({.pan = -50});
        control.move({.pan = -50, .zoom = 20}); // skipped, because the stop follows at once
        control.move({});
        QTRY_VERIFY(!control.isBusy());
        QCOMPARE(moves(), QStringList({"-50 0 0", "0 0 0"}));

        // The device does not take the stop at first.
        control.move({.tilt = 30});
        QTRY_VERIFY(!control.isBusy());
        m_web->statuses[path] = "503 Service Unavailable";
        control.move({});
        QTest::qWait(700);
        QVERIFY(control.isBusy());
        m_web->statuses.clear();
        QTRY_VERIFY(!control.isBusy());
        QCOMPARE(lastMove(), "0 0 0");
        for (const QString &request : m_web->requests)
            QCOMPARE(request, "PUT " + path); // nothing else is ever sent
    }

    void releaseStopsFirst()
    {
        m_web->documents[nativePath + "/1/continuous"] = "<ResponseStatus/>";
        QPointer control = new PtzControl(m_device, m_login, 1);
        control->move({.pan = 100});
        control->release();
        QTRY_VERIFY(!control);
        QCOMPARE(moves(), QStringList({"100 0 0", "0 0 0"}));
        control = new PtzControl(m_device, m_login, 1);
        control->probe();
        control->release();
        QTRY_VERIFY(!control);
    }

    void refusalIsReportedOnce()
    {
        const QString path = nativePath + "/1/continuous";
        m_web->documents[path] = "<ResponseStatus/>";
        m_web->statuses[path] = "403 Forbidden";
        PtzControl control(m_device, m_login, 1);
        QSignalSpy failed(&control, &PtzControl::failed);
        control.move({.pan = 10});
        QVERIFY(failed.wait());
        QCOMPARE(failed.first().first().value<Error>(), Error::NotAllowed);
        control.move({});
        QTest::qWait(500);
        QCOMPARE(moves(), QStringList{"10 0 0"});

        PtzControl wrong(m_device, {m_web->user, "falsch"}, 1);
        QSignalSpy probed(&wrong, &PtzControl::probed);
        wrong.probe();
        QVERIFY(probed.wait());
        QCOMPARE(probed.first().first().value<Error>(), Error::LoginRejected);
        QCOMPARE(m_web->badLogins, 1);
    }

    void movesWhileHeld()
    {
        useDome();
        QWidget grid;
        PtzPanel panel([this](const Device &) { return GridView::Access{m_device, m_login, {}}; });
        panel.takeKeysFrom(&grid);
        grid.show();
        panel.setSpeed(40);
        panel.setCamera(Camera{m_device, 1});
        QTRY_VERIFY(panel.isVisible());
        m_web->contents.clear();

        auto *left = panel.findChild<QToolButton *>("downLeft");
        QTest::mousePress(left, Qt::LeftButton);
        QTRY_COMPARE(moves(), QStringList{"-40 -40 0"});
        QTest::mouseRelease(left, Qt::LeftButton);
        QTRY_COMPARE(moves().size(), 2);
        QCOMPARE(lastMove(), "0 0 0");

        QTest::keyClick(&grid, Qt::Key_Up); // chooses a tile
        QTest::keyPress(&grid, Qt::Key_Up, Qt::ShiftModifier);
        QTRY_COMPARE(lastMove(), "0 40 0");
        QTest::keyPress(&grid, Qt::Key_Plus);
        QTRY_COMPARE(lastMove(), "0 40 40");
        QTest::keyRelease(&grid, Qt::Key_Plus);
        QTest::keyRelease(&grid, Qt::Key_Up); // without the shift key
        QTRY_COMPARE(lastMove(), "0 0 0");

        QTest::keyPress(&grid, Qt::Key_Minus);
        QTRY_COMPARE(lastMove(), "0 0 -40");
        QFocusEvent away(QEvent::FocusOut);
        QCoreApplication::sendEvent(&grid, &away);
        QTRY_COMPARE(lastMove(), "0 0 0");
    }

    void cameraStandsStillAfterwards()
    {
        useDome();
        auto panel = std::make_unique<PtzPanel>(
            [this](const Device &) { return GridView::Access{m_device, m_login, {}}; });
        const auto hold = [&] {
            panel->setCamera(Camera{m_device, 1});
            QTRY_VERIFY(panel->isVisible());
            QTest::mousePress(panel->findChild<QToolButton *>("right"), Qt::LeftButton);
            QTRY_COMPARE(lastMove(), "50 0 0");
        };
        hold();
        panel->setCamera(Camera{m_device, 2}); // a fixed camera
        QVERIFY(!panel->isVisible());
        QTRY_COMPARE(lastMove(), "0 0 0");
        hold();
        panel->hide();
        QTRY_COMPARE(lastMove(), "0 0 0");
        panel->setCamera(std::nullopt);
        hold();
        panel.reset(); // the end of the program
        QCOMPARE(lastMove(), "0 0 0");
    }

private:
    void useDome()
    {
        m_web->documents = {
            {nativePath, list(channel(1, 1, "<panSupport>true</panSupport><zoomSupport>true</zoomSupport>"))},
            {nativePath + "/1/continuous", "<ResponseStatus/>"}};
    }
    // "pan tilt zoom" of every movement
    QStringList moves() const
    {
        QStringList result;
        for (const QByteArray &content : m_web->contents) {
            static const QRegularExpression speeds("<pan>(.*)</pan><tilt>(.*)</tilt><zoom>(.*)</zoom>");
            const auto match = speeds.match(QString::fromUtf8(content));
            result << match.captured(1) + u' ' + match.captured(2) + u' ' + match.captured(3);
        }
        return result;
    }

    QString lastMove() const { return moves().value(moves().size() - 1); }

    std::unique_ptr<FakeDevice> m_web;
    Credentials m_login;
    Device m_device;
};

QTEST_MAIN(TestPtz)
#include "tst_ptz.moc"
