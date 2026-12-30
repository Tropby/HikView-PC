#include "FakeDevice.h"
#include "TestCertificates.h"
#include "ui/DeviceDialog.h"
#include "ui/DevicePanel.h"
#include "ui/LoginDialog.h"

#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTest>
#include <QTreeWidget>

class TestDevicePanel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); } // not the real settings
    void init()
    {
        QFile::remove(DeviceStore::defaultPath());
        m_fake = std::make_unique<FakeDevice>();
        m_fake->documents = {{"/ISAPI/System/deviceInfo", m_fake->info()}};
        restart();
    }
    void cleanup()
    {
        m_panel.reset();
        QFile::remove(DeviceStore::defaultPath());
    }

    void showsOnlyUsableDevices()
    {
        DiscoveredDevice alarm = device("127.0.0.3", "ALARM-0001");
        alarm.hasVideo = false;
        DiscoveredDevice foreign = device("127.0.0.4", "OTHER-0001");
        foreign.hikvision = false;
        m_panel->showFound({device("127.0.0.10", "SERIAL-0010"), device("127.0.0.2", "SERIAL-0002"),
                            alarm, foreign}, true);
        QCOMPARE(found()->childCount(), 2);
        QVERIFY(text(0).contains("127.0.0.2")); // sorted by number, not by text
        m_panel->showFound({device("127.0.0.10", "SERIAL-0010")}, true);
        QCOMPARE(found()->childCount(), 1);
        QVERIFY(own()->isHidden());
    }

    void doesNotOpenInactiveDevice()
    {
        DiscoveredDevice fresh = device("127.0.0.1", "SERIAL-0001");
        fresh.activated = false;
        m_panel->showFound({fresh}, true);
        activate(first());
        QVERIFY(!dialog());
        QVERIFY(message().contains("aktivieren"));
    }

    void wrongPasswordAsksAgainWithoutRetrying()
    {
        m_panel->showFound({fakeDevice()}, true);
        activate(first());
        logIn("falsch", true);
        QTRY_VERIFY(dialog() && dialog()->findChild<QLabel *>("problem"));
        QTest::qWait(300);
        QCOMPARE(m_fake->badLogins, 1);
        QVERIFY(!QFile::exists(DeviceStore::defaultPath()));
        QCOMPARE(dialog()->findChildren<QLineEdit *>().at(0)->text(), m_fake->user);
        QVERIFY(dialog()->remember());

        QSignalSpy streams(m_panel.get(), &DevicePanel::cameraChosen);
        logIn(m_fake->password, true);
        QTRY_COMPARE(streams.count(), 1);
        QCOMPARE(m_fake->badLogins, 1);
    }

    void addedDeviceSurvivesRestartAndCanBeRemoved()
    {
        m_panel->showFound({fakeDevice()}, true);
        QCOMPARE(found()->childCount(), 1);
        activate(first());
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        logIn(m_fake->password, true);
        QTRY_COMPARE(cameras.count(), 1);
        QCOMPARE(found()->childCount(), 0);
        QCOMPARE(own()->childCount(), 1);

        restart();
        QCOMPARE(own()->childCount(), 1);
        const int requests = m_fake->requests.size();
        const auto account = m_panel->accounts().value(0);
        QCOMPARE(account.credentials->password, m_fake->password);
        QCOMPARE(account.channels.size(), 1);
        m_panel->showFound({}, true); // stays although the search did not find it
        QVERIFY(text(0).contains("nicht gefunden"));
        m_panel->showFound({fakeDevice()}, true);
        QCOMPARE(own()->childCount(), 1);
        QCOMPARE(found()->childCount(), 0);

        QSignalSpy again(m_panel.get(), &DevicePanel::cameraChosen);
        activate(first());
        QCOMPARE(again.count(), 1); // no new login necessary
        QCOMPARE(m_fake->requests.size(), requests);

        m_tree->setCurrentItem(first());
        QSignalSpy removed(m_panel.get(), &DevicePanel::deviceRemoved);
        m_tree->actions().last()->trigger();
        m_panel->findChild<QMessageBox *>()->button(QMessageBox::Cancel)->click();
        QCOMPARE(removed.count(), 0);
        QTRY_VERIFY(!m_panel->findChild<QMessageBox *>());
        m_tree->actions().last()->trigger();
        m_panel->findChild<QMessageBox *>()->button(QMessageBox::Yes)->click();
        QCOMPARE(removed.count(), 1);
        QCOMPARE(found()->childCount(), 1); // still in the network
        restart();
        QCOMPARE(own()->childCount(), 0);
    }

    void passwordIsOnlySavedOnRequest()
    {
        m_panel->showFound({fakeDevice()}, true);
        activate(first());
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        logIn(m_fake->password, false);
        QTRY_COMPARE(cameras.count(), 1);
        restart();
        QCOMPARE(own()->childCount(), 1);
        QVERIFY(!m_panel->accounts().first().credentials);
        QVERIFY(text(0).contains("Anmeldung nötig"));
        activate(first());
        QVERIFY(dialog());
        QCOMPARE(dialog()->findChildren<QLineEdit *>().at(0)->text(), m_fake->user);
        QVERIFY(!dialog()->remember());
    }

    void oldFilesGetTheirChannels()
    {
        {
            DeviceStore store;
            QVERIFY(store.save({fakeAccount(), m_fake->user, m_fake->password, {}}));
        }
        restart();
        QTRY_COMPARE(m_panel->accounts().first().channels.size(), 1);
        QVERIFY(!dialog());
    }

    void outdatedPasswordAtStartIsTriedOnceAndQuietly()
    {
        {
            DeviceStore store;
            QVERIFY(store.save({fakeAccount(), m_fake->user, "veraltet", {}}));
        }
        restart();
        QTRY_VERIFY(message().contains("falsch"));
        QTest::qWait(300);
        QVERIFY(!dialog());
        QCOMPARE(m_fake->badLogins, 1);
    }

    void newAddressIsReportedAndSaved()
    {
        addFake();
        QSignalSpy changed(m_panel.get(), &DevicePanel::deviceChanged);
        DiscoveredDevice moved = fakeDevice();
        moved.address = QHostAddress("127.0.0.9");
        m_panel->showFound({moved}, true);
        QCOMPARE(changed.count(), 1);
        restart();
        QCOMPARE(m_panel->accounts().first().device.host, "127.0.0.9");
        QCOMPARE(m_panel->accounts().first().credentials->password, m_fake->password);
    }

    void typoKeepsTheWorkingLogin()
    {
        m_panel->showFound({fakeDevice()}, true);
        activate(first());
        QSignalSpy streams(m_panel.get(), &DevicePanel::cameraChosen);
        logIn(m_fake->password, false);
        QTRY_COMPARE(streams.count(), 1);
        m_tree->setCurrentItem(first());
        m_tree->actions().at(3)->trigger();
        logIn("tippfehler", false);
        QTRY_VERIFY(dialog() && dialog()->findChild<QLabel *>("problem"));
        dialog()->reject();
        QCOMPARE(m_panel->accounts().first().credentials->password, m_fake->password);
    }

    void recorderShowsChannels()
    {
        m_fake->documents.insert(
            "/ISAPI/ContentMgmt/InputProxy/channels",
            "<L><InputProxyChannel><id>10</id><name>Hof</name></InputProxyChannel>"
            "<InputProxyChannel><id>2</id><name>Tor</name></InputProxyChannel></L>");
        m_panel->showFound({fakeDevice()}, true);
        m_tree->setCurrentItem(first());
        activate(first());
        QSignalSpy streams(m_panel.get(), &DevicePanel::cameraChosen);
        logIn(m_fake->password, false);
        QTRY_COMPARE(first()->childCount(), 2);
        QTreeWidgetItem *device = first();
        QCOMPARE(streams.count(), 0);
        QVERIFY(device->isExpanded());
        QCOMPARE(m_tree->currentItem(), device->child(0));
        QVERIFY(device->child(1)->text(0).contains("Hof"));

        m_tree->setFocus();
        QTest::keyClick(m_tree, Qt::Key_Down);
        QTest::keyClick(m_tree, Qt::Key_Return);
        QCOMPARE(streams.count(), 1);
        QCOMPARE(streams.first().first().value<Camera>().channel, 10);

        m_panel->showFound({fakeDevice()}, true); // a new search leaves the channels alone
        QCOMPARE(first()->childCount(), 2);
    }

    void stepsThroughAllCameras()
    {
        openRecorder();
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        connect(m_panel.get(), &DevicePanel::cameraChosen, m_panel.get(),
                [this](const Camera &camera) { m_panel->setCurrentCamera(camera); });
        const auto last = [&] { return cameras.last().first().value<Camera>().channel; };
        m_panel->step(+1); // empty tile: begins with the first channel
        QCOMPARE(last(), 2);
        m_panel->step(+1); // channel 3 is offline
        QCOMPARE(last(), 10);
        QCOMPARE(m_tree->currentItem()->text(0), "10  Hof");
        QVERIFY(m_tree->currentItem()->font(0).bold());
        m_panel->step(+1);
        QCOMPARE(last(), 2);
        m_panel->step(-1);
        QCOMPARE(last(), 10);
        m_panel->setCurrentCamera(std::nullopt);
        m_panel->step(-1);
        QCOMPARE(last(), 10);
        m_panel->rejectLogin(fakeAccount());
        cameras.clear();
        m_panel->step(+1);
        QCOMPARE(cameras.count(), 0);
    }

    void lateLoginDoesNotReplaceTheCurrentCamera()
    {
        openRecorder();
        FakeDevice slow;
        slow.documents = {{"/ISAPI/System/deviceInfo", slow.info("SECOND-DEVICE-1")}};
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        m_panel->openDevice({.serialNumber = "SECOND-DEVICE-1", .host = "127.0.0.1",
                             .httpPort = slow.serverPort(), .title = "Zwei"},
                            Credentials{slow.user, slow.password});
        activate(recorder()->child(0)); // before the login has finished
        QCOMPARE(cameras.count(), 1);
        QTRY_COMPARE(m_panel->accounts().size(), 2);
        QCOMPARE(cameras.count(), 1);
    }

    void deviceIsAddedByAddress()
    {
        m_panel->addDevice();
        LoginDialog *d = dialog();
        QVERIFY(d);
        const auto fields = d->findChildren<QLineEdit *>();
        fields.at(0)->setText(m_fake->user);
        fields.at(1)->setText(m_fake->password);
        auto *ok = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(!ok->isEnabled()); // no address yet
        auto *address = d->findChild<QLineEdit *>("address");
        address->setText("rtsp://127.0.0.1");
        QVERIFY(!ok->isEnabled());
        address->setText(QString("http://127.0.0.1:%1").arg(m_fake->serverPort()));
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        ok->click();
        QTRY_COMPARE(cameras.count(), 1);
        QCOMPARE(m_panel->accounts().size(), 1);
        QCOMPARE(m_panel->accounts().first().device.host, "127.0.0.1");
        QCOMPARE(m_fake->badLogins, 0);
    }

    void devicesCanBeNamed()
    {
        m_panel->showFound({fakeDevice()}, true);
        activate(first());
        dialog()->findChild<QLineEdit *>("name")->setText("  Einfahrt ");
        logIn("falsch", true);
        QTRY_VERIFY(dialog() && dialog()->findChild<QLabel *>("problem"));
        QCOMPARE(dialog()->findChild<QLineEdit *>("name")->text(), "Einfahrt"); // not lost
        logIn(m_fake->password, true);
        QTRY_COMPARE(own()->childCount(), 1);
        QVERIFY(text(0).startsWith("Einfahrt\n127.0.0.1"));

        m_panel->showFound({fakeDevice()}, true); // a search brings back the model only
        QVERIFY(text(0).startsWith("Einfahrt\n"));
        restart();
        QVERIFY(text(0).startsWith("Einfahrt\n"));

        const auto rename = [this](const QString &name) {
            m_tree->setCurrentItem(first());
            m_tree->setFocus();
            QTest::keyClick(m_tree, Qt::Key_F2);
            auto *edit = m_panel->findChild<DeviceDialog *>();
            QVERIFY(edit);
            edit->findChild<QLineEdit *>("name")->setText(name);
            edit->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        };
        QSignalSpy changed(m_panel.get(), &DevicePanel::deviceChanged);
        rename("Rekorder Keller");
        QCOMPARE(changed.count(), 1);
        QVERIFY(text(0).startsWith("Rekorder Keller\n"));
        QCOMPARE((Camera{m_panel->accounts().first().device, 1, "Tor"}).title(), "Tor (Rekorder Keller)");
        rename("");
        QVERIFY(text(0).startsWith("DS-TEST\n"));
        restart();
        QVERIFY(text(0).startsWith("DS-TEST\n"));
    }

    void addressAndPortsCanBeEdited()
    {
        addFake();
        const Device before = m_panel->accounts().first().device;
        FakeDevice other; // the same device at another port
        other.documents = m_fake->documents;
        QSignalSpy replaced(m_panel.get(), &DevicePanel::deviceReplaced);
        QSignalSpy changed(m_panel.get(), &DevicePanel::deviceChanged);
        edit("localhost", other.serverPort(), 8554);
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(replaced.count(), 1);
        QCOMPARE(other.badLogins, 0);
        restart();
        QCOMPARE(m_panel->accounts().size(), 1);
        const auto account = m_panel->accounts().first();
        QCOMPARE(account.device.host, "localhost");
        QCOMPARE(account.device.httpPort, other.serverPort());
        QCOMPARE(account.device.rtspPort, 8554);
        QCOMPARE(account.device.serialNumber, before.serialNumber);
        QCOMPARE(account.credentials->password, m_fake->password);
    }

    void unreachableAddressIsKept()
    {
        addFake();
        QTcpServer closed;
        QVERIFY(closed.listen(QHostAddress::LocalHost));
        const quint16 port = closed.serverPort();
        closed.close();
        QSignalSpy changed(m_panel.get(), &DevicePanel::deviceChanged);
        edit("127.0.0.1", port, 554);
        QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 15000);
        QVERIFY(message().contains("antwortet nicht"));
        QVERIFY(m_panel->accounts().first().credentials);
        restart();
        QCOMPARE(m_panel->accounts().first().device.httpPort, port);
    }

    void wrongPasswordAtNewAddressIsTriedOnce()
    {
        addFake();
        FakeDevice other;
        other.password = "anders";
        QSignalSpy changed(m_panel.get(), &DevicePanel::deviceChanged);
        edit("127.0.0.1", other.serverPort(), 554);
        QTRY_VERIFY(dialog());
        QCOMPARE(changed.count(), 1);
        QVERIFY(!m_panel->accounts().first().credentials); // nobody tries it again
        QCOMPARE(other.badLogins, 1);
    }

    void replacedCameraKeepsItsPlace()
    {
        addFake();
        FakeDevice other;
        other.documents = {{"/ISAPI/System/deviceInfo", other.info("DS-NEW20210101AAWR987654321")}};
        QSignalSpy replaced(m_panel.get(), &DevicePanel::deviceReplaced);
        edit("127.0.0.1", other.serverPort(), 554);
        QTRY_COMPARE(replaced.count(), 1);
        QCOMPARE(m_panel->accounts().size(), 1);
        QCOMPARE(m_panel->accounts().first().device.serialNumber, "DS-NEW20210101AAWR987654321");
        restart();
        QCOMPARE(m_panel->accounts().size(), 1);
    }

    // Port forwarding: several devices share one address.
    void devicesBehindOneAddressStayApart()
    {
        addFake();
        DeviceStore store;
        QCOMPARE(store.load(), DeviceStore::LoadResult::Ok);
        QVERIFY(store.save({{.serialNumber = "SERIAL-0002", .host = "localhost", .httpPort = 80, .rtspPort = 554}, "u", {}, {{1, "Tor"}}}));
        restart();
        for (int i = 0; i < own()->childCount(); ++i) {
            if (text(i).contains("127.0.0.1"))
                m_tree->setCurrentItem(own()->child(i));
        }
        QSignalSpy replaced(m_panel.get(), &DevicePanel::deviceReplaced);
        edit("localhost", m_fake->serverPort(), 8554, false);
        QTRY_COMPARE(replaced.count(), 1);
        restart();
        QCOMPARE(m_panel->accounts().size(), 2);
        QVERIFY(m_panel->accounts().at(0).device.serialNumber != m_panel->accounts().at(1).device.serialNumber);
    }

    void addressOfAnotherDeviceIsRefused()
    {
        addFake();
        DeviceStore store;
        QCOMPARE(store.load(), DeviceStore::LoadResult::Ok);
        QVERIFY(store.save({{.serialNumber = "SERIAL-0002", .host = "127.0.0.2", .name = "Tor"}, "u", {}, {{1, "Tor"}}}));
        restart();
        m_tree->setCurrentItem(first());
        QVERIFY(text(0).contains("127.0.0.1"));
        edit("127.0.0.2", 80, 554);
        auto *open = m_panel->findChild<DeviceDialog *>();
        QVERIFY(open && open->isVisible());
        QVERIFY(open->findChild<QLabel *>("problem")->text().contains("Tor"));
        open->reject();
        QCOMPARE(m_panel->accounts().first().device.host, "127.0.0.1");
    }

    void certificateIsConfirmedOnce()
    {
        FakeDevice secure;
        secure.encryption = TestCertificates::configuration();
        secure.documents = m_fake->documents;
        const auto question = [this] { return m_panel->findChild<QMessageBox *>(); };
        const auto answer = [&](QMessageBox::StandardButton button) {
            question()->button(button)->click();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        };
        m_panel->addDevice();
        auto *address = dialog()->findChild<QLineEdit *>("address");
        auto *https = dialog()->findChild<QCheckBox *>("https");
        https->setChecked(true);
        QCOMPARE(dialog()->device().httpPort, 443);
        https->setChecked(false);
        QCOMPARE(dialog()->device().httpPort, 80);
        address->setText(QString("https://127.0.0.1:%1").arg(secure.serverPort()));
        QVERIFY(https->isChecked());
        const auto fields = dialog()->findChildren<QLineEdit *>();
        fields.at(0)->setText(secure.user);
        fields.at(1)->setText(secure.password);
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        dialog()->accept();
        QTRY_VERIFY(question());
        QVERIFY(question()->text().contains("SHA-256"));
        QVERIFY(secure.requests.isEmpty());
        answer(QMessageBox::Yes);
        QTRY_COMPARE(cameras.count(), 1);
        QVERIFY(m_panel->accounts().first().device.https);

        // The search knows nothing of HTTPS.
        restart();
        m_panel->showFound({fakeDevice()}, true);
        const Device stored = m_panel->accounts().first().device;
        QVERIFY(stored.https);
        QCOMPARE(stored.httpPort, secure.serverPort());
        const auto reload = [&] {
            m_tree->setCurrentItem(first());
            m_tree->actions().at(1)->trigger();
        };
        const auto before = secure.requests.size();
        reload();
        QTRY_VERIFY(secure.requests.size() > before);
        QTest::qWait(300);
        QVERIFY(!question());

        secure.encryption = TestCertificates::configuration(true);
        const auto requests = secure.requests.size();
        reload();
        QTRY_VERIFY(question());
        QCOMPARE(question()->defaultButton(), question()->button(QMessageBox::Cancel));
        answer(QMessageBox::Cancel);
        QCOMPARE(secure.requests.size(), requests);
        QCOMPARE(m_panel->accounts().first().device.certificate, stored.certificate);
        QVERIFY(m_panel->accounts().first().credentials);

        // Back to HTTP, and again to HTTPS by way of the edit dialog
        QSignalSpy replaced(m_panel.get(), &DevicePanel::deviceReplaced);
        edit("127.0.0.1", m_fake->serverPort(), 554, true, false);
        QTRY_COMPARE(replaced.count(), 1);
        QVERIFY(!m_panel->accounts().first().device.https);
        QVERIFY(m_panel->accounts().first().device.certificate.isEmpty());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        edit("127.0.0.1", secure.serverPort(), 554, true, true);
        QTRY_VERIFY(question());
        answer(QMessageBox::Cancel);
        QVERIFY(message().contains("Nicht geändert"));
        QVERIFY(!m_panel->accounts().first().device.https);
        edit("127.0.0.1", secure.serverPort(), 554, true, true);
        QTRY_VERIFY(question());
        answer(QMessageBox::Yes);
        QTRY_COMPARE(replaced.count(), 2);
        QVERIFY(m_panel->accounts().first().device.https);
        QVERIFY(m_panel->accounts().first().device.certificate != stored.certificate);
        QCOMPARE(m_panel->accounts().size(), 1);
    }

    void channelCountCanBeEntered()
    {
        m_panel->showFound({fakeDevice()}, true); // the fake refuses the channel list
        activate(first());
        logIn(m_fake->password, true);
        QTRY_COMPARE(own()->childCount(), 1);
        m_tree->setCurrentItem(first());
        QAction *action = m_tree->actions().at(4);
        QVERIFY(action->isVisible());
        QSignalSpy changed(m_panel.get(), &DevicePanel::deviceChanged);
        action->trigger();
        auto *question = m_panel->findChild<QInputDialog *>();
        QVERIFY(question);
        question->setIntValue(4);
        question->accept();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(first()->childCount(), 4);
        restart();
        QCOMPARE(m_panel->accounts().first().channels.size(), 4);
    }

    void digitsSelectChannel()
    {
        m_panel->enterDigit(1);
        QVERIFY(message().contains("Rekorder"));
        openRecorder();
        QSignalSpy cameras(m_panel.get(), &DevicePanel::cameraChosen);
        m_panel->enterDigit(2); // unambiguous, so at once
        QCOMPARE(cameras.count(), 1);
        m_panel->enterDigit(1); // could become 10
        QCOMPARE(cameras.count(), 1);
        m_panel->enterDigit(0);
        QCOMPARE(cameras.count(), 2);
        m_panel->enterDigit(3); // offline cameras can still be tried on request
        QCOMPARE(cameras.count(), 3);
        m_panel->enterDigit(1);
        QTRY_VERIFY(message().contains("Kanal 1 gibt es"));
        QCOMPARE(cameras.count(), 3);
    }

    void offersAllChannelsForTheGrid()
    {
        openRecorder();
        QSignalSpy fill(m_panel.get(), &DevicePanel::fillRequested);
        m_tree->setCurrentItem(recorder());
        m_tree->actions().at(0)->trigger();
        QCOMPARE(fill.first().first().value<QList<Camera>>().size(), 3);
    }

    void tellsAboutDamagedSettings()
    {
        QFile file(DeviceStore::defaultPath());
        QVERIFY(QDir().mkpath(QFileInfo(file).path()) && file.open(QIODevice::WriteOnly));
        file.write("broken");
        file.close();
        restart();
        m_panel->showFound({}, true);
        QVERIFY(message().contains("Sicherung"));
        QDir dir = QFileInfo(file).dir();
        const auto backups = dir.entryList({"devices.json.*.bak"});
        QCOMPARE(backups.size(), 1);
        dir.remove(backups.first());
    }

private:
    QTreeWidgetItem *own() const { return m_tree->topLevelItem(0); }
    QTreeWidgetItem *found() const { return m_tree->topLevelItem(1); }
    QTreeWidgetItem *first() const
    {
        return own()->childCount() > 0 ? own()->child(0) : found()->child(0);
    }
    QTreeWidgetItem *recorder() const
    {
        for (const QTreeWidgetItem *group : {own(), found()}) {
            for (int i = 0; i < group->childCount(); ++i) {
                if (group->child(i)->text(0).startsWith("DS-TEST"))
                    return group->child(i);
            }
        }
        return nullptr;
    }
    Device fakeAccount() const
    {
        return {.serialNumber = "DS-TEST20200101AAWR123456789", .host = "127.0.0.1",
                .httpPort = m_fake->serverPort(), .title = "DS-TEST"};
    }
    void addFake()
    {
        m_panel->showFound({fakeDevice()}, true);
        activate(first());
        logIn(m_fake->password, true);
        QTRY_COMPARE(own()->childCount(), 1);
    }
    // Channels 2, 3 (offline) and 10
    void openRecorder()
    {
        m_fake->documents.insert(
            "/ISAPI/ContentMgmt/InputProxy/channels",
            "<L><InputProxyChannel><id>10</id><name>Hof</name></InputProxyChannel>"
            "<InputProxyChannel><id>3</id><name>Weg</name></InputProxyChannel>"
            "<InputProxyChannel><id>2</id><name>Tor</name></InputProxyChannel></L>");
        m_fake->documents.insert(
            "/ISAPI/ContentMgmt/InputProxy/channels/status",
            "<L><InputProxyChannelStatus><id>3</id><online>false</online>"
            "</InputProxyChannelStatus></L>");
        m_panel->showFound({fakeDevice()}, true);
        m_tree->setCurrentItem(recorder());
        activate(recorder());
        logIn(m_fake->password, false);
        QTRY_COMPARE(recorder()->childCount(), 3);
    }
    static DiscoveredDevice device(const QString &ip, const QString &serial)
    {
        DiscoveredDevice device;
        device.address = QHostAddress(ip);
        device.model = "DS-TEST";
        device.serialNumber = serial;
        device.mac = serial;
        device.hikvision = true;
        return device;
    }
    DiscoveredDevice fakeDevice() const
    {
        DiscoveredDevice result = device("127.0.0.1", "DS-TEST20200101AAWR123456789");
        result.httpPort = m_fake->serverPort();
        return result;
    }
    void restart()
    {
        m_panel = std::make_unique<DevicePanel>();
        m_panel->show();
        m_tree = m_panel->findChild<QTreeWidget *>();
        QVERIFY(QTest::qWaitForWindowActive(m_panel.get()));
    }
    QString text(int row) const { return (own()->childCount() > 0 ? own() : found())->child(row)->text(0); }
    QString message() const { return m_panel->findChild<QLabel *>("message")->text(); }
    void activate(QTreeWidgetItem *item) { emit m_tree->itemActivated(item, 0); }
    void edit(const QString &address, int httpPort, int rtspPort, bool chooseFirst = true,
              bool https = false)
    {
        if (chooseFirst)
            m_tree->setCurrentItem(first());
        // A dialog may just have been closed. Windows needs a moment until keys arrive here again.
        QTRY_VERIFY(!QApplication::activeModalWidget());
        m_panel->activateWindow();
        m_tree->setFocus();
        QTRY_COMPARE(QApplication::activeWindow(), m_panel->window());
        QTRY_COMPARE(QApplication::focusWidget(), m_tree);
        QTest::keyClick(m_tree, Qt::Key_F2);
        auto *edit = m_panel->findChild<DeviceDialog *>();
        QVERIFY(edit);
        edit->findChild<QLineEdit *>("address")->setText(address);
        edit->findChild<QCheckBox *>("https")->setChecked(https);
        edit->findChild<QSpinBox *>("httpPort")->setValue(httpPort);
        edit->findChild<QSpinBox *>("rtspPort")->setValue(rtspPort);
        edit->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    }
    LoginDialog *dialog() const
    {
        for (auto *dialog : m_panel->findChildren<LoginDialog *>()) {
            if (dialog->isVisible())
                return dialog;
        }
        return nullptr;
    }
    void logIn(const QString &password, bool remember)
    {
        LoginDialog *d = dialog();
        QVERIFY(d);
        const auto fields = d->findChildren<QLineEdit *>();
        auto *ok = d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        fields.at(1)->clear();
        QVERIFY(!ok->isEnabled());
        fields.at(0)->setText(m_fake->user);
        fields.at(1)->setText(password);
        QCOMPARE(fields.at(1)->echoMode(), QLineEdit::Password);
        d->findChild<QCheckBox *>()->setChecked(remember);
        ok->click();
    }

    std::unique_ptr<FakeDevice> m_fake;
    std::unique_ptr<DevicePanel> m_panel;
    QTreeWidget *m_tree = nullptr;
};

QTEST_MAIN(TestDevicePanel)
#include "tst_devicepanel.moc"
