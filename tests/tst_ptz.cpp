#include "FakeDevice.h"
#include "isapi/IsapiRequest.h"
#include "ui/PtzPanel.h"

#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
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
        QTest::keyClick(&grid, Qt::Key_Plus, Qt::AltModifier); // only enlarges the picture
        QTest::qWait(300);
        QCOMPARE(lastMove(), "0 40 0");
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

    void presetsCanBeCalled()
    {
        useDome();
        QByteArray presets;
        for (int id = 1; id <= 110; ++id)
            presets += "<PTZPreset><enabled>" + QByteArray(id == 2 ? "false" : id == 4 ? "0" : id == 5 ? "1" : "true") + "</enabled><id>"
                + QByteArray::number(id) + "</id><presetName>"
                + (id == 1 ? QByteArray("Tor &amp; Hof") : id == 3 ? QByteArray() : "Ort " + QByteArray::number(id % 7))
                + "</presetName></PTZPreset>";
        const QString path = nativePath + "/1/presets";
        m_web->documents[path] = "<PTZPresetList>" + presets + "</PTZPresetList>";
        for (int id = 1; id <= 110; ++id)
            m_web->documents[path + QString("/%1/goto").arg(id)] = "<ResponseStatus/>";
        QWidget grid;
        PtzPanel panel([this](const Device &) { return GridView::Access{m_device, m_login, {}}; });
        panel.takeKeysFrom(&grid);
        grid.show();
        panel.setCamera(Camera{m_device, 1});
        const auto buttons = [&] { return panel.findChild<QWidget *>("presetList")->findChildren<QPushButton *>(); };
        // Without 2 and 4, which are not set, and the commands 33 to 49 and 90 to 105.
        QTRY_COMPARE(buttons().size(), 110 - 2 - 17 - 16);
        QCOMPARE(buttons().at(0)->accessibleName(), "Tor & Hof");
        QCOMPARE(buttons().at(1)->accessibleName(), "Preset 3");
        QVERIFY(panel.findChild<QWidget *>("presets")->height() < 130);

        m_web->requests.clear();
        QTest::keyPress(&grid, Qt::Key_Up, Qt::ShiftModifier);
        QTRY_COMPARE(lastMove(), "0 50 0");
        buttons().at(0)->click(); // stops before that
        QTRY_COMPARE(m_web->requests.size(), 3);
        QCOMPARE(lastMove(), "0 0 0");
        QCOMPARE(m_web->requests.last(), "PUT " + path + "/1/goto");

        QTest::keyClick(&grid, Qt::Key_P);
        auto *menu = grid.findChild<QMenu *>();
        QVERIFY(menu);
        QTest::keyClick(menu, Qt::Key_Down);
        QTest::keyClick(menu, Qt::Key_Return);
        QTRY_COMPARE(m_web->requests.last(), "PUT " + path + "/3/goto");

        m_web->statuses[path + "/1/goto"] = "403 Forbidden";
        buttons().at(0)->click();
        QTRY_VERIFY(panel.findChild<QLabel *>("problem")->isVisible());
        panel.setCamera(Camera{m_device, 2});
        QVERIFY(buttons().isEmpty());
    }

    void focusFindsItsPlace_data()
    {
        QTest::addColumn<bool>("proxy");
        QTest::addColumn<QString>("focus");
        QTest::newRow("camera") << false << "/ISAPI/System/Video/inputs/channels/9/focus";
        QTest::newRow("analog") << false << "/ISAPI/Image/channels/9/focus";
        QTest::newRow("recorder") << true << "/ISAPI/ContentMgmt/ImageProxy/channels/1/focus";
        QTest::newRow("recorder itself") << true << "/ISAPI/System/Video/inputs/channels/9/focus";
        QTest::newRow("nowhere") << true << "";
    }
    void focusFindsItsPlace()
    {
        QFETCH(bool, proxy);
        QFETCH(QString, focus);
        if (proxy)
            m_web->documents = {{"/ISAPI/Streaming/channels/901", "<StreamingChannel><dynVideoInputChannelID>1</dynVideoInputChannelID></StreamingChannel>"},
                                {proxyPath + "/1/capabilities", capabilities(100, 100)}};
        m_web->documents[focus] = "<ResponseStatus/>";
        PtzControl control(m_device, m_login, 9);
        QSignalSpy probed(&control, &PtzControl::probed);
        QSignalSpy failed(&control, &PtzControl::failed);
        control.probe();
        QVERIFY(probed.wait());
        m_web->contents.clear();
        control.move({.focus = -30});
        QTRY_VERIFY(!control.isBusy());
        QCOMPARE(failed.count(), int(focus.isEmpty()));
        if (!focus.isEmpty()) {
            QCOMPARE(m_web->requests.last(), "PUT " + focus);
            QVERIFY(m_web->contents.last().contains("<focus>-30</focus>"));
            const auto count = m_web->requests.size();
            control.move({});
            QTRY_VERIFY(!control.isBusy());
            QCOMPARE(m_web->requests.size(), count + 1); // knows the place now
            QCOMPARE(m_web->requests.last(), "PUT " + focus);
            QVERIFY(m_web->contents.last().contains("<focus>0</focus>"));
        }
        for (const QString &request : m_web->requests)
            QVERIFY(!request.contains("onfiguration") && !request.contains("reset")); // no settings
    }

    void movementAndFocusAreBothStopped()
    {
        useDome();
        const QString focus = "/ISAPI/System/Video/inputs/channels/1/focus";
        m_web->documents[focus] = "<ResponseStatus/>";
        QPointer control = new PtzControl(m_device, m_login, 1);
        control->move({.pan = 20, .focus = 40});
        QTRY_VERIFY(!control->isBusy());
        QCOMPARE(m_web->requests.size(), 2);
        m_web->statuses[focus] = "503 Service Unavailable";
        control->release();
        QTest::qWait(500);
        QVERIFY(control);
        m_web->statuses.clear();
        QTRY_VERIFY(!control);
        QVERIFY(m_web->contents.last(1).first().contains(">0<"));
        QCOMPARE(m_web->requests.last(), "PUT " + nativePath + "/1/continuous");
        QVERIFY(m_web->contents.at(m_web->contents.size() - 2).contains("<focus>0</focus>"));
    }

    void focusWithMouseAndKeyboard()
    {
        useDome();
        m_web->documents["/ISAPI/System/Video/inputs/channels/1/focus"] = "<ResponseStatus/>";
        QWidget grid;
        PtzPanel panel([this](const Device &) { return GridView::Access{m_device, m_login, {}}; });
        panel.takeKeysFrom(&grid);
        grid.show();
        panel.setCamera(Camera{m_device, 1});
        QTRY_VERIFY(panel.isVisible());
        const auto last = [this] { return m_web->contents.isEmpty() ? QByteArray() : m_web->contents.last(); };
        auto *farther = panel.findChild<QToolButton *>("farther");
        QTest::mousePress(farther, Qt::LeftButton);
        QTRY_VERIFY(last().contains("<focus>50</focus>"));
        QTest::mouseRelease(farther, Qt::LeftButton);
        QTRY_VERIFY(last().contains("<focus>0</focus>"));
        QTest::keyPress(&grid, Qt::Key_Minus, Qt::ControlModifier);
        QTRY_VERIFY(last().contains("<focus>-50</focus>"));
        QTest::keyRelease(&grid, Qt::Key_Minus); // the control key was released before
        QTRY_VERIFY(last().contains("<focus>0</focus>"));
        QCOMPARE(moves().filter("50").size(), 0); // no zoom
    }

    // As a real recorder answers: everything is enabled, only number 1 was ever set.
    void neverSetPresetsAreHidden()
    {
        useDome();
        QByteArray presets;
        for (int id = 1; id <= 256; ++id)
            presets += "<PTZPreset><enabled>true</enabled><id>" + QByteArray::number(id) + "</id><presetName>"
                + (id == 1 ? "Camera3Preset1" : "Preset " + QByteArray::number(id)) + "</presetName></PTZPreset>";
        m_web->documents[nativePath + "/1/presets"] = "<PTZPresetList>" + presets + "</PTZPresetList>";
        m_web->documents[nativePath + "/1/presets/2/goto"] = "<ResponseStatus/>";
        QWidget grid;
        PtzPanel panel([this](const Device &) { return GridView::Access{m_device, m_login, {}}; });
        panel.takeKeysFrom(&grid);
        grid.show();
        panel.setCamera(Camera{m_device, 1});
        const auto buttons = [&] { return panel.findChild<QWidget *>("presetList")->findChildren<QPushButton *>(); };
        QTRY_COMPARE(buttons().size(), 1);
        QCOMPARE(buttons().first()->accessibleName(), "Camera3Preset1");
        auto *all = panel.findChild<QToolButton *>("allPresets");
        QVERIFY(all->isVisible());
        all->click();
        QCOMPARE(buttons().size(), 256 - 17 - 16);
        all->click();
        QCOMPARE(buttons().size(), 1);

        QTest::keyClick(&grid, Qt::Key_P);
        auto *menu = grid.findChild<QMenu *>();
        QCOMPARE(menu->actions().size(), 3); // with a separator
        menu->actions().last()->trigger();
        QVERIFY(all->isChecked());
        menu->close();
        menu = grid.findChildren<QMenu *>().last();
        QCOMPARE(menu->actions().size(), 256 - 17 - 16);
        menu->actions().at(1)->trigger();
        menu->close();
        QTRY_COMPARE(m_web->requests.last(), "PUT " + nativePath + "/1/presets/2/goto");
    }

    // A camera that lists only a few is believed, whatever their names are.
    void fewPresetsAreBelieved()
    {
        useDome();
        m_web->documents[nativePath + "/1/presets"] =
            "<PTZPresetList><PTZPreset><enabled>true</enabled><id>2</id><presetName>Preset 2</presetName>"
            "</PTZPreset></PTZPresetList>";
        PtzPanel panel([this](const Device &) { return GridView::Access{m_device, m_login, {}}; });
        panel.setCamera(Camera{m_device, 1});
        QTRY_COMPARE(panel.findChild<QWidget *>("presetList")->findChildren<QPushButton *>().size(), 1);
        QVERIFY(!panel.findChild<QToolButton *>("allPresets")->isVisible());
    }

    void commandsAreNeverCalled()
    {
        PtzControl control(m_device, m_login, 1);
        QNetworkAccessManager network;
        for (const int id : {-1, 0, 33, 34, 39, 46, 92, 93, 94, 95, 99, 105}) {
            control.callPreset(id);
            QVERIFY(!IsapiRequest::callPreset(network, m_device, m_login, 1, true, id));
        }
        QVERIFY(!control.isBusy());
        for (const int id : {1, 32, 50, 89, 106, 300})
            QVERIFY(IsapiRequest::isPosition(id));
        QTest::qWait(200);
        QVERIFY(m_web->requests.isEmpty());
    }

    void presetsBehindRecorder_data()
    {
        QTest::addColumn<QString>("path");
        QTest::newRow("passed on") << proxyPath + "/1/presets";
        QTest::newRow("own place") << nativePath + "/9/presets";
    }
    void presetsBehindRecorder()
    {
        QFETCH(QString, path);
        m_web->documents = {
            {"/ISAPI/Streaming/channels/901", "<StreamingChannel><dynVideoInputChannelID>1</dynVideoInputChannelID></StreamingChannel>"},
            {proxyPath + "/1/capabilities", capabilities(100, 100)},
            {path, "<PTZPresetList><PTZPreset><id>5</id><presetName>Tor</presetName></PTZPreset></PTZPresetList>"},
            {path + "/5/goto", "<ResponseStatus/>"}};
        PtzControl control(m_device, m_login, 9);
        QSignalSpy probed(&control, &PtzControl::probed);
        QSignalSpy loaded(&control, &PtzControl::presetsLoaded);
        control.probe();
        QVERIFY(probed.wait());
        control.loadPresets();
        QVERIFY(loaded.wait());
        QCOMPARE(loaded.first().first().value<QList<PtzControl::Preset>>(),
                 (QList<PtzControl::Preset>{{5, "Tor"}}));
        control.callPreset(5);
        QTRY_VERIFY(!control.isBusy());
        QCOMPARE(m_web->requests.last(), "PUT " + path + "/5/goto");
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
