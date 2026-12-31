#include "FakeCamera.h"
#include "storage/DeviceStore.h"
#include "system/SingleInstance.h"
#include "system/TaskbarPreview.h"
#include "ui/BackupDialog.h"
#include "ui/DeviceDialog.h"
#include "ui/DevicePanel.h"
#include "ui/GridView.h"
#include "ui/LiveView.h"
#include "ui/LoadPanel.h"
#include "ui/LockDialog.h"
#include "ui/Language.h"
#include "ui/MainWindow.h"
#include "ui/PlaybackView.h"
#include "ui/PtzPanel.h"
#include "ui/SceneBar.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"
#include "ui/UpdateCheck.h"

#include <QAbstractNativeEventFilter>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QTabBar>
#include <QTcpServer>
#include <QTcpSocket>
#include <QToolBar>
#include <QToolButton>
#include <QTemporaryDir>
#include <QFile>
#include <QRegularExpression>
#include <QTest>

#include <optional>
#include <thread>
#include <QToolButton>
#include <QTreeWidget>

#include <qt_windows.h>

#include <algorithm>

class TestMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true); // not the real settings
        UpdateCheck::address = QUrl("http://127.0.0.1:9"); // nor the real server
        Theme::apply(Settings::Design::Light); // sizes as in the program
    }
    void init()
    {
        removeSettings();
        DeviceStore store;
        QVERIFY(store.save({m_device, "u", "p", {{1, "Tor"}, {2, "Hof"}}}));
        restart();
    }
    void cleanup()
    {
        m_window.reset();
        removeSettings();
    }

    void manyScenesCanBeReached()
    {
        Theme::apply(Settings::Design::Light);
        QAction cycle;
        SceneBar bar(&cycle);
        bar.resize(700, 40);
        QStringList names;
        for (int i = 1; i <= 19; ++i)
            names << QString("Szene %1").arg(i);
        bar.setScenes(names, 0);
        bar.show();
        auto *scenes = bar.findChild<QTabBar *>();
        const auto arrows = scenes->findChildren<QToolButton *>();
        QCOMPARE(arrows.size(), 2);
        QTRY_VERIFY(arrows.at(0)->isVisible() && arrows.at(1)->isVisible());
        for (const QToolButton *arrow : arrows)
            QVERIFY(arrow->width() >= 30 && !arrow->toolTip().isEmpty());
        for (int i = 0; i < 19; ++i)
            QTest::mouseClick(arrows.at(1), Qt::LeftButton);
        QVERIFY(scenes->tabRect(18).right() <= scenes->width());
    }

    void gridIsRestoredAndStartsByItself()
    {
        QTcpServer camera;
        QVERIFY(camera.listen(QHostAddress::LocalHost));
        Device device = m_device;
        device.rtspPort = camera.serverPort();
        DeviceStore store;
        QCOMPARE(store.load(), DeviceStore::LoadResult::Ok);
        QVERIFY(store.save({device, "u", "p", {{1, "Tor"}, {2, "Hof"}}}));
        restart();

        QTest::keyClick(m_grid, Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(m_grid->layoutKind(), GridLayout::Nine);
        m_grid->select(4);
        QTest::keyClick(m_grid, Qt::Key_PageDown);
        QTest::keyClick(m_grid, Qt::Key_PageDown);
        QCOMPARE(m_grid->selectedCamera()->name, "Hof");

        restart();
        QCOMPARE(m_grid->layoutKind(), GridLayout::Nine);
        QCOMPARE(m_grid->content().cameras[4]->channel, 2);
        QTRY_COMPARE(m_grid->view(4)->player().state(), VlcPlayer::State::Connecting);
    }

    // Without a serial number a device is only known by its address.
    void editedDeviceStaysInAllScenes()
    {
        const Device before{.host = "127.0.0.1", .rtspPort = 1, .title = "NVR"};
        m_window.reset(); // saves for the last time
        SceneList scenes;
        scenes.scenes = {{"A"}, {"B"}};
        scenes.scenes[0].content.cameras[0] = Camera{before, 1, "Tor"};
        scenes.scenes[1].content.cameras[2] = Camera{before, 2, "Hof"};
        QVERIFY(SceneStore().save(scenes));
        QVERIFY(DeviceStore().save({before, "u", {}, {{1, "Tor"}, {2, "Hof"}}}));
        restart();
        auto *tree = m_window->findChild<QTreeWidget *>();
        tree->setCurrentItem(tree->topLevelItem(0)->child(0));
        tree->setFocus();
        QTest::keyClick(tree, Qt::Key_F2);
        auto *edit = m_window->findChild<DeviceDialog *>();
        QVERIFY(edit);
        edit->findChild<QLineEdit *>("address")->setText("127.0.0.7");
        edit->findChild<QSpinBox *>("rtspPort")->setValue(2);
        edit->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(m_grid->content().cameras[0]->device.host, "127.0.0.7");
        restart();
        SceneStore again;
        const SceneList stored = again.load();
        QCOMPARE(stored.scenes[0].content.cameras[0]->device.host, "127.0.0.7");
        QCOMPARE(stored.scenes[1].content.cameras[2]->device.host, "127.0.0.7");
        QCOMPARE(stored.scenes[1].content.cameras[2]->device.rtspPort, 2);
    }

    void doubleClickEnlargesAndRestores()
    {
        m_grid->setCamera(1, Camera{m_device, 1, "Tor"});
        QTest::mouseDClick(m_grid->view(1), Qt::LeftButton);
        QVERIFY(m_grid->isEnlarged());
        QTRY_VERIFY(m_window->isFullScreen());
        QTRY_COMPARE(m_grid->view(1)->size(), m_window->size());
        QTest::keyClick(m_grid, Qt::Key_PageDown);
        QCOMPARE(m_grid->selectedCamera()->channel, 2);
        QTest::keyClick(m_grid, Qt::Key_Escape);
        QTRY_VERIFY(!m_window->isFullScreen());
        QVERIFY(!m_grid->isEnlarged());
        QCOMPARE(m_grid->selectedCamera()->channel, 1);

        // From a full screen grid it goes back to the full screen grid.
        QTest::keyClick(m_grid, Qt::Key_F);
        QTRY_VERIFY(m_window->isFullScreen());
        QTest::keyClick(m_grid, Qt::Key_Return);
        QVERIFY(m_grid->isEnlarged());
        QTest::keyClick(m_grid, Qt::Key_Return);
        QVERIFY(!m_grid->isEnlarged());
        QVERIFY(m_window->isFullScreen());
        QTest::keyClick(m_grid, Qt::Key_F11);
        QTRY_VERIFY(!m_window->isFullScreen());
    }

    void maximizedWindowComesBackDirectly()
    {
        // Every size the window has on the screen, even if only for a moment
        struct Sizes : QAbstractNativeEventFilter
        {
            HWND window = nullptr;
            QList<QSize> seen;
            bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override
            {
                const auto *msg = static_cast<MSG *>(message);
                RECT rect;
                if (msg->hwnd == window && msg->message == WM_WINDOWPOSCHANGED
                    && GetWindowRect(window, &rect)) {
                    seen << QSize(rect.right - rect.left, rect.bottom - rect.top);
                }
                return false;
            }
        } sizes;

        const QRect normal = m_window->geometry();
        m_window->showMaximized();
        QTRY_VERIFY(m_window->isMaximized());
        QTest::qWait(300);
        const QRect maximized = m_window->geometry();
        for (int round = 0; round < 2; ++round) {
            QTest::keyClick(m_grid, Qt::Key_F);
            QTRY_VERIFY(m_window->isFullScreen());
            QTRY_COMPARE(m_window->size(), m_window->screen()->size());
            sizes.window = reinterpret_cast<HWND>(m_window->winId());
            sizes.seen.clear();
            qApp->installNativeEventFilter(&sizes);
            QTest::keyClick(m_grid, Qt::Key_F);
            QTRY_VERIFY(m_window->isMaximized());
            QTest::qWait(300);
            qApp->removeNativeEventFilter(&sizes);
            QCOMPARE(m_window->geometry(), maximized);
            QVERIFY(!sizes.seen.isEmpty());
            for (const QSize &size : std::as_const(sizes.seen))
                QVERIFY2(size.width() >= maximized.width(), qPrintable(QString::number(size.width())));
        }
        m_window->showNormal();
        QTRY_COMPARE(m_window->geometry(), normal);
        // From a normal window it goes back to the normal window.
        QTest::keyClick(m_grid, Qt::Key_F);
        QTRY_VERIFY(m_window->isFullScreen());
        QTest::keyClick(m_grid, Qt::Key_F);
        QTRY_COMPARE(m_window->geometry(), normal);
        QVERIFY(!m_window->isMaximized());
    }

    void windowIsRemembered()
    {
        const auto panelWidth = [this] { return m_window->findChild<DevicePanel *>()->width(); };
        const QRect place(m_window->screen()->availableGeometry().topLeft() + QPoint(90, 70), QSize(1130, 700));
        m_window->setGeometry(place);
        m_window->findChild<QSplitter *>()->setSizes({350, 780});
        const int width = panelWidth();
        QVERIFY(width > 320);
        m_window->close();
        restart();
        QTRY_COMPARE(m_window->geometry(), place);
        QCOMPARE(panelWidth(), width);

        // Closed in full screen, with a maximized window behind it
        m_window->showMaximized();
        QTRY_VERIFY(m_window->isMaximized());
        for (int round = 0; round < 3; ++round) {
            QTest::keyClick(m_grid, Qt::Key_F);
            QTRY_COMPARE(m_window->isFullScreen(), round != 1);
            QTest::qWait(300);
        }
        m_window->close();
        restart();
        QTRY_VERIFY(m_window->isMaximized());
        QVERIFY(!m_window->isFullScreen());
        m_window->showNormal();
        QTRY_COMPARE(m_window->geometry(), place);
        QCOMPARE(panelWidth(), width);
    }

    void pointerIsHiddenInFullScreen()
    {
        QTest::keyClick(m_grid, Qt::Key_F);
        QTRY_VERIFY(m_window->isFullScreen());
        QVERIFY(!QApplication::overrideCursor());
        const QPoint pointer = QCursor::pos();
        QTest::qWait(4000);
        if (QCursor::pos() != pointer)
            QSKIP("Somebody is using the mouse");
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::overrideCursor(), 4000);
        QCOMPARE(QApplication::overrideCursor()->shape(), Qt::BlankCursor);
        QMenu menu;
        menu.addAction("x");
        menu.popup(m_window->geometry().center());
        QTRY_VERIFY(!QApplication::overrideCursor());
        menu.close();
        QTRY_VERIFY_WITH_TIMEOUT(QApplication::overrideCursor(), 8000);
        QTest::keyClick(m_grid, Qt::Key_F);
        QVERIFY(!QApplication::overrideCursor());
    }

    void secondStartShowsTheWindow()
    {
        const QString name = "HikView-PC test";
        const auto startAgain = [&](std::optional<bool> &result) {
            return std::thread([&result, name] { result = SingleInstance(name).start(8000); });
        };
        std::optional<bool> result;
        auto first = std::make_unique<SingleInstance>(name);
        QVERIFY(first->start());
        m_window->showMaximized();
        QTRY_VERIFY(m_window->isMaximized());
        m_window->showMinimized();
        QTRY_VERIFY(m_window->isMinimized());
        std::thread second = startAgain(result);
        QTest::qWait(1000);
        second.join();
        QCOMPARE(result, false);
        QVERIFY(!m_window->isMinimized() && m_window->isMaximized());

        // One that is just ending does not answer. The new one takes over.
        m_window->hide();
        second = startAgain(result);
        QTest::qWait(300);
        first.reset();
        second.join();
        QCOMPARE(result, true);
    }

    void screenStaysOnWhileVideoIsVisible()
    {
        const auto isKeptOn = [] {
            // Tells the previous state, which is put back at once.
            const EXECUTION_STATE before = SetThreadExecutionState(ES_CONTINUOUS);
            SetThreadExecutionState(before | ES_CONTINUOUS);
            return bool(before & ES_DISPLAY_REQUIRED);
        };
        FakeCamera camera;
        camera.open = camera.plays = true;
        DeviceStore store;
        Device device = m_device;
        device.rtspPort = camera.serverPort();
        QVERIFY(store.save({device, "u", "p", {{1, "Tor"}}}));
        restart();
        m_grid->setCamera(0, Camera{device, 1, "Tor"});
        QVERIFY(!isKeptOn());
        QTRY_VERIFY_WITH_TIMEOUT(isKeptOn(), 15'000);
        m_window->showMinimized();
        QTRY_VERIFY(!isKeptOn());
        m_window->showNormal();
        QTRY_VERIFY(isKeptOn());
        m_window.reset();
        QVERIFY(!isKeptOn());
        restart();
    }

    void emptyTileIsNotEnlarged()
    {
        QTest::mouseDClick(m_grid->view(2), Qt::LeftButton);
        QVERIFY(!m_grid->isEnlarged());
        QVERIFY(!m_window->isFullScreen());
    }

    void keysToggleSoundAndQuality()
    {
        QTest::keyClick(m_grid, Qt::Key_M);
        QVERIFY(!m_grid->view(0)->player().isMuted());
        QVERIFY(m_grid->usesSubStream());
        QTest::keyClick(m_grid, Qt::Key_S);
        QVERIFY(!m_grid->usesSubStream());
    }

    void scenesAreAddedSwitchedAndRestored()
    {
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        QTest::mouseClick(m_window->findChild<SceneBar *>()->findChild<QToolButton *>("addScene"), Qt::LeftButton);
        QCOMPARE(tabs()->count(), 2);
        QCOMPARE(tabs()->currentIndex(), 1);
        QVERIFY(!m_grid->content().cameras[0]);
        QTest::keyClick(m_grid, Qt::Key_1, Qt::ControlModifier);
        m_grid->setCamera(0, Camera{m_device, 2, "Hof"});

        QTest::keyClick(m_grid, Qt::Key_PageDown, Qt::ControlModifier); // wraps around
        QCOMPARE(tabs()->currentIndex(), 0);
        QCOMPARE(m_grid->layoutKind(), GridLayout::Four);
        QCOMPARE(m_grid->content().cameras[0]->name, "Tor");
        tabs()->setCurrentIndex(1);
        QCOMPARE(m_grid->layoutKind(), GridLayout::Single);

        // Rename the visible scene and move it to the front.
        emit tabs()->tabBarDoubleClicked(1);
        auto *dialog = m_window->findChild<QInputDialog *>();
        QVERIFY(dialog);
        dialog->setTextValue("  Hof & Tor ");
        dialog->accept();
        QCOMPARE(tabs()->tabText(1), "Hof && Tor");
        tabs()->moveTab(1, 0);
        QCOMPARE(m_grid->content().cameras[0]->name, "Hof");

        restart();
        QCOMPARE(tabs()->count(), 2);
        QCOMPARE(tabs()->currentIndex(), 0);
        QCOMPARE(tabs()->tabText(0), "Hof && Tor");
        QVERIFY(tabs()->height() > 10);
        QCOMPARE(m_grid->content().cameras[0]->name, "Hof");
        tabs()->setCurrentIndex(1);
        QCOMPARE(m_grid->content().cameras[0]->name, "Tor");
    }

    void scenesAreRemoved()
    {
        auto *bar = m_window->findChild<SceneBar *>();
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        emit bar->duplicateRequested(0);
        QCOMPARE(m_grid->content().cameras[0]->name, "Tor");
        m_grid->setCamera(0, Camera{m_device, 2, "Hof"});
        emit bar->addRequested();
        QCOMPARE(tabs()->currentIndex(), 2);
        const auto remove = [&](int index, QMessageBox::StandardButton answer) {
            emit bar->removeRequested(index);
            m_window->findChild<QMessageBox *>()->button(answer)->click();
            QTRY_VERIFY(!m_window->findChild<QMessageBox *>());
        };
        remove(0, QMessageBox::Cancel);
        QCOMPARE(tabs()->count(), 3);
        remove(0, QMessageBox::Yes);
        QCOMPARE(tabs()->currentIndex(), 1);
        QVERIFY(!m_grid->content().cameras[0]);
        remove(1, QMessageBox::Yes); // the visible one
        QCOMPARE(tabs()->count(), 1);
        QCOMPARE(m_grid->content().cameras[0]->name, "Hof");
    }

    void scenesChangeByThemselves()
    {
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        emit m_window->findChild<SceneBar *>()->addRequested();
        m_window->findChild<QTimer *>("cycle")->setInterval(5); // instead of a second
        QTest::qWait(300);
        QCOMPARE(tabs()->currentIndex(), 1); // not without the check mark
        auto *check = m_window->findChild<SceneBar *>()->findChild<QCheckBox *>();
        check->click();
        QTRY_COMPARE(tabs()->currentIndex(), 0);
        QTRY_COMPARE(tabs()->currentIndex(), 1);
        QTRY_COMPARE(tabs()->currentIndex(), 0);

        // An enlarged camera stays until the user leaves it.
        m_grid->select(0);
        QTest::keyClick(m_grid, Qt::Key_Return);
        QVERIFY(m_grid->isEnlarged());
        QTest::qWait(400);
        QVERIFY(m_grid->isEnlarged());
        QTest::keyClick(m_grid, Qt::Key_Escape);
        QTRY_COMPARE(tabs()->currentIndex(), 1);

        QTest::keyClick(m_grid, Qt::Key_A);
        QVERIFY(!check->isChecked());
        const int index = tabs()->currentIndex();
        QTest::qWait(300);
        QCOMPARE(tabs()->currentIndex(), index);
    }

    void speaksEnglish()
    {
        const auto texts = [&] {
            QStringList result;
            for (const QAction *action : m_window->actions())
                result << action->text();
            return result;
        };
        QVERIFY(texts().contains("Wiedergabe"));
        Language::apply(Settings::Language::English);
        restart();
        QVERIFY(texts().contains("Playback"));
        QVERIFY(!texts().contains("Wiedergabe"));
        QCOMPARE(SceneList().scenes.first().name, "Scene 1");
        Language::apply(Settings::Language::German);
        restart();
        QVERIFY(texts().contains("Wiedergabe"));
    }

    void translationIsComplete()
    {
        QFile file(QFINDTESTDATA("../translations/hikview_en.ts"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString all = QString::fromUtf8(file.readAll());
        static const QRegularExpression message("<source>(.*?)</source>.*?<translation([^>]*)>(.*?)</translation>",
                                                QRegularExpression::DotMatchesEverythingOption);
        static const QRegularExpression placeholder("%\\d");
        const auto placeholders = [](const QString &text) {
            QStringList result;
            for (const auto &match : placeholder.globalMatch(text))
                result << match.captured();
            result.sort();
            return result;
        };
        int count = 0;
        for (const auto &match : message.globalMatch(all)) {
            ++count;
            const QByteArray source = match.captured(1).toUtf8();
            QVERIFY2(match.captured(2).isEmpty() && !match.captured(3).isEmpty(), source);
            QVERIFY2(placeholders(match.captured(1)) == placeholders(match.captured(3)), source);
        }
        QVERIFY(count > 200);
    }

    void deviceIsRemovedFromEveryScene()
    {
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        emit m_window->findChild<SceneBar *>()->addRequested();
        m_grid->setCamera(0, Camera{m_device, 2, "Hof"});
        emit m_window->findChild<DevicePanel *>()->deviceRemoved(m_device);
        for (const Scene &scene : SceneStore().load().scenes)
            QVERIFY(!scene.content.cameras[0]);
    }

    void settingsShowNewVersion_data()
    {
        QTest::addColumn<QByteArray>("target");
        QTest::addColumn<QString>("text");
        const QByteArray tag = "https://github.com/Tropby/HikView-PC/releases/tag/v";
        QTest::newRow("newer") << QByteArray(tag + "0.12.10")
                               << QString("<a href=\"%1\">Version 0.12.10 ist verfügbar</a>")
                                      .arg(QString::fromLatin1(tag + "0.12.10"));
        QTest::newRow("same") << QByteArray(tag + "0.12.9") << QString("Das ist die neueste Version.");
        QTest::newRow("older") << QByteArray(tag + "0.9.0") << QString("Das ist die neueste Version.");
        QTest::newRow("useless") << QByteArray("https://example.org/\"><b>")
                                 << QString("Es ließ sich nicht feststellen, ob es eine neue Version gibt.");
    }
    void settingsShowNewVersion()
    {
        QFETCH(QByteArray, target);
        QFETCH(QString, text);
        QTcpServer server;
        int requests = 0;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&requests, socket, target] {
                ++requests;
                socket->readAll();
                socket->write("HTTP/1.1 302 Found\r\nContent-Length: 0\r\nLocation: " + target + "\r\n\r\n");
            });
        });
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto restore = qScopeGuard([address = UpdateCheck::address] {
            UpdateCheck::address = address;
            QCoreApplication::setApplicationVersion({});
        });
        UpdateCheck::address = QUrl(QString("http://127.0.0.1:%1").arg(server.serverPort()));
        QCoreApplication::setApplicationVersion("0.12.9");
        restart();
        QTest::qWait(300);
        QCOMPARE(requests, 0); // not at start
        SettingsDialog dialog({});
        const auto labels = dialog.findChildren<QLabel *>("hint");
        QTRY_VERIFY(std::ranges::any_of(labels, [&](QLabel *label) { return label->text() == text; }));
        QCOMPARE(requests, 1);
    }

    void backupIsSavedAndRestored()
    {
        QTemporaryDir folder;
        const QString file = folder.filePath("x.hikview");
        BackupDialog save;
        const auto edit = [](QDialog &dialog, const char *name) { return dialog.findChild<QLineEdit *>(name); };
        QPushButton *ok = save.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QVERIFY(ok->isEnabled()); // without passwords
        edit(save, "passphrase")->setText("kurz");
        edit(save, "again")->setText("kurz");
        QVERIFY(!ok->isEnabled());
        edit(save, "passphrase")->setText("lang genug");
        QVERIFY(!ok->isEnabled());
        edit(save, "again")->setText("lang genug");
        QVERIFY(ok->isEnabled());
        QCOMPARE(save.saveTo(file), QString());

        DeviceStore store;
        store.load();
        QVERIFY(store.remove(m_device));
        restart();
        Backup backup;
        QCOMPARE(backup.open(file), Backup::Result::Ok);
        BackupDialog restore(backup);
        int restored = 0;
        connect(&restore, &BackupDialog::restored, this, [&] { ++restored; });
        restore.show();
        ok = restore.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        edit(restore, "passphrase")->setText("falsch");
        ok->click();
        QCOMPARE(restored, 0);
        QCOMPARE(restore.findChild<QLabel *>("problem")->text(), "Das Kennwort stimmt nicht.");
        edit(restore, "passphrase")->setText("lang genug");
        ok->click();
        QCOMPARE(restored, 1);
        QVERIFY(!restore.isVisible());
        m_window.reset(); // must not write its own state over it
        store.load();
        QCOMPARE(store.entries().size(), 1);
        QCOMPARE(store.entries().first().password.value_or(QString()), "p");
    }

    void lockedProgramCannotBeChanged()
    {
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        m_window->findChild<QToolButton *>("addScene")->click();
        QCOMPARE(tabs()->count(), 2);
        tabs()->setCurrentIndex(0);
        const auto shortcut = [this](Qt::Key key, Qt::KeyboardModifiers modifiers = {}) {
            m_grid->setFocus();
            QTest::keyClick(m_grid, key, modifiers);
        };
        const auto type = [](QDialog *dialog, const char *name, const QString &text) {
            dialog->findChild<QLineEdit *>(name)->setText(text);
        };
        const auto lock = [&](const QString &password, const QString &again) {
            shortcut(Qt::Key_Comma, Qt::ControlModifier);
            auto *settings = m_window->findChild<SettingsDialog *>();
            QVERIFY(settings);
            settings->findChild<QCheckBox *>("keepAwake")->setChecked(false);
            settings->findChild<QPushButton *>("lock")->click();
            auto *dialog = settings->findChild<LockDialog *>();
            QVERIFY(dialog);
            type(dialog, "password", password);
            type(dialog, "again", again);
            dialog->accept();
        };
        lock("abcd", "abce");
        QVERIFY(!Settings::load().isLocked());
        auto *open = m_window->findChild<LockDialog *>();
        type(open, "again", "abcd");
        open->accept();
        QVERIFY(Settings::load().isLocked());
        QVERIFY(!Settings::load().keepAwake); // changed in the same dialog
        QFile file(Settings::defaultPath());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("abcd"));
        file.close();

        for (const bool afterRestart : {false, true}) {
            if (afterRestart)
                restart();
            QTRY_VERIFY(!m_window->findChild<SettingsDialog *>());
            QVERIFY(!m_window->findChild<DevicePanel *>()->isVisible());
            QVERIFY(!m_window->findChild<QToolButton *>("addScene")->isVisible());
            QVERIFY(!tabs()->isMovable());
            QVERIFY(m_grid->view(1)->statusText() == "Keine Kamera");
            const SceneList before = SceneStore().load();
            shortcut(Qt::Key_Delete);
            shortcut(Qt::Key_PageDown);
            shortcut(Qt::Key_2);
            shortcut(Qt::Key_3, Qt::ControlModifier);
            shortcut(Qt::Key_G);
            shortcut(Qt::Key_A);
            shortcut(Qt::Key_N, Qt::ControlModifier);
            emit tabs()->tabBarDoubleClicked(0);
            emit tabs()->customContextMenuRequested(tabs()->tabRect(0).center());
            QTest::qWait(1200); // a digit is waited for
            QVERIFY(!QApplication::activeModalWidget() && !QApplication::activePopupWidget());
            QVERIFY(!m_window->findChild<DevicePanel *>()->isVisible());
            QVERIFY(m_grid->content().cameras[0] && m_grid->content().cameras[0]->channel == 1);
            QCOMPARE(m_grid->layoutKind(), before.scenes.first().content.layout);
            QVERIFY(!Settings::load().cycleScenes);

            // Watching still works.
            shortcut(Qt::Key_Tab, Qt::ControlModifier);
            QCOMPARE(tabs()->currentIndex(), 1);
            QCOMPARE(SceneStore().load().current, 0);
            shortcut(Qt::Key_Tab, Qt::ControlModifier);
            shortcut(Qt::Key_F);
            QVERIFY(m_window->isFullScreen());
            shortcut(Qt::Key_Escape);
            QVERIFY(!m_window->isFullScreen());
            QVERIFY(!m_window->findChild<DevicePanel *>()->isVisible());
            shortcut(Qt::Key_W);
            auto *playback = m_window->findChild<PlaybackView *>();
            QVERIFY(playback->isVisible());
            // Here the devices are needed, but only to choose from them.
            auto *panel = m_window->findChild<DevicePanel *>();
            auto *tree = panel->findChild<QTreeWidget *>();
            QVERIFY(tree->isVisible());
            for (const QPushButton *button : panel->findChildren<QPushButton *>())
                QVERIFY2(!button->isVisible(), qPrintable(button->text()));
            QTreeWidgetItem *device = tree->topLevelItem(0)->child(0);
            tree->setCurrentItem(device);
            QStringList offered;
            for (const QAction *action : tree->actions()) {
                if (action->isVisible() && !action->isSeparator())
                    offered << action->text();
            }
            QCOMPARE(offered, QStringList("Alle Kanäle ins Raster"));
            tree->setFocus();
            QTest::keyClick(tree, Qt::Key_F2);
            QTest::keyClick(tree, Qt::Key_Delete);
            QVERIFY(!QApplication::activeModalWidget());
            emit tree->itemActivated(device->child(1), 0);
            QVERIFY(playback->camera() && playback->camera()->channel == 2);
            emit tree->itemActivated(device->child(0), 0);
            QTest::keyClick(m_window.get(), Qt::Key_L);
            QVERIFY(m_grid->isVisible() && !panel->isVisible());
            QVERIFY(m_grid->content().cameras[0]->channel == 1);

            QContextMenuEvent request(QContextMenuEvent::Keyboard, {}, {});
            QApplication::sendEvent(m_grid, &request);
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);
            QStringList texts;
            for (const QAction *action : menu->actions()) {
                if (action->isVisible() && !action->isSeparator())
                    texts << action->text();
            }
            menu->close();
            QVERIFY(texts.contains("Entsperren") && texts.contains("Szene"));
            for (const char *text : {"Kamera wählen", "Raster", "Substream", "Feld leeren (Entf)", "Einstellungen"})
                QVERIFY2(!texts.contains(QString(text)), text);
            for (const QAction *action : menu->findChildren<QAction *>())
                QVERIFY(action->text() != "Raster" || !action->isVisible());
        }

        shortcut(Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(!m_window->findChild<SettingsDialog *>());
        auto *unlock = m_window->findChild<LockDialog *>();
        QVERIFY(unlock);
        type(unlock, "password", "falsch");
        unlock->accept();
        QCOMPARE(unlock->findChild<QLabel *>("problem")->text(), "Das Passwort stimmt nicht.");
        QVERIFY(Settings::load().isLocked());
        type(unlock, "password", "abcd");
        unlock->accept();
        QVERIFY(!Settings::load().isLocked());
        QVERIFY(m_window->findChild<DevicePanel *>()->isVisible());
        QVERIFY(m_window->findChild<QToolButton *>("addScene")->isVisible());
        QTRY_VERIFY(!m_window->findChild<LockDialog *>());

        lock({}, {}); // with the same password as before
        QVERIFY(Settings::load().isLocked());
    }

    void camerasCannotBeMovedWhileLocked()
    {
        FakeCamera camera;
        camera.open = camera.plays = true;
        FakeDevice web;
        const QString path = "/ISAPI/PTZCtrl/channels";
        web.documents = {{path, "<PTZChannelList><PTZChannel><id>1</id><videoInputID>1</videoInputID><panSupport>true</panSupport>"
                                "<tiltSupport>true</tiltSupport><zoomSupport>true</zoomSupport></PTZChannel></PTZChannelList>"},
                         {path + "/1/continuous", "<ResponseStatus/>"}};
        const Device dome{.serialNumber = "SERIAL-002", .host = "127.0.0.1", .httpPort = web.serverPort(),
                          .rtspPort = camera.serverPort(), .title = "Dome"};
        m_window.reset();
        removeSettings();
        QVERIFY(DeviceStore().save({dome, web.user, web.password, {{1, "Tor"}}}));
        SceneList scenes;
        scenes.scenes.first().content.cameras[0] = Camera{dome, 1, "Tor"};
        QVERIFY(SceneStore().save(scenes));
        Settings settings;
        settings.locked = true;
        settings.lock = "x";
        QVERIFY(settings.save());
        restart();
        auto *ptz = m_window->findChild<PtzPanel *>();
        auto *devices = m_window->findChild<DevicePanel *>();
        QTRY_VERIFY_WITH_TIMEOUT(m_grid->streamCount().visible == 1, 15000);
        m_grid->setFocus();
        QTest::keyClick(m_grid, Qt::Key_Left, Qt::ShiftModifier);
        QTest::qWait(500);
        QVERIFY(ptz->isHidden() && !devices->isVisible());
        for (const QString &request : std::as_const(web.requests))
            QVERIFY(!request.contains("PTZCtrl")); // not even asked for
    }

    void motionIsMarkedInTheLivePicture()
    {
        FakeCamera camera;
        camera.open = camera.plays = true;
        FakeDevice web;
        web.documents["/ISAPI/Event/notification/alertStream"] = "\r\n";
        const Device device{.serialNumber = "SERIAL-002", .host = "127.0.0.1", .httpPort = web.serverPort(),
                            .rtspPort = camera.serverPort(), .title = "NVR"};
        m_window.reset();
        removeSettings();
        QVERIFY(DeviceStore().save({device, web.user, web.password, {{1, "Tor"}, {2, "Hof"}}}));
        SceneList scenes;
        scenes.scenes.first().content.cameras[0] = Camera{device, 1, "Tor"};
        scenes.scenes.first().content.cameras[1] = Camera{device, 2, "Hof"};
        QVERIFY(SceneStore().save(scenes));
        restart();
        const auto marked = [this](int tile) { // the line around the tile
            const QRect picture = m_grid->view(tile)->geometry();
            const QImage image = m_grid->grab().toImage();
            const double scale = image.devicePixelRatio();
            for (int x = 0; x <= picture.left() && x < 10; ++x) {
                if (image.pixel(QPointF((picture.left() - x) * scale, picture.center().y() * scale).toPoint()) == Theme::busy)
                    return true;
            }
            return false;
        };
        QTRY_COMPARE_WITH_TIMEOUT(web.listeners.size(), 1, 15000); // one is enough for both cameras
        QVERIFY(!marked(0) && !marked(1));
        web.sendToListeners(FakeDevice::alert(2, "VMD"));
        QTRY_VERIFY(marked(1));
        QVERIFY(!marked(0));

        // Can be switched off, and then nobody listens any more.
        QTest::keyClick(m_grid, Qt::Key_Comma, Qt::ControlModifier);
        auto *dialog = m_window->findChild<SettingsDialog *>();
        QVERIFY(dialog);
        dialog->findChild<QCheckBox *>("showMotion")->setChecked(false);
        dialog->accept();
        QVERIFY(!Settings::load().showMotion);
        QVERIFY(!marked(1));
        QTRY_VERIFY(!web.listeners.first() || web.listeners.first()->state() != QAbstractSocket::ConnectedState);
    }

    void onePlusFiveIsOfferedAndRestored()
    {
        m_grid->setCamera(0, Camera{m_device, 1, QString(80, QChar(0x57))});
        m_grid->select(0);
        QTest::qWait(50);
        QTest::keyClick(m_grid, Qt::Key_6, Qt::ControlModifier);
        QCOMPARE(m_grid->layoutKind(), GridLayout::OnePlusFive);
        QCOMPARE(m_window->width(), 1280);
        for (const QToolButton *button : m_window->findChild<QToolBar *>()->findChildren<QToolButton *>()) {
            if (button->objectName() == "qt_toolbar_ext_button")
                QVERIFY(!button->isVisible()); // all buttons have room
        }
        restart();
        QCOMPARE(m_grid->layoutKind(), GridLayout::OnePlusFive);
    }

    void taskbarShowsTheWholeWindow()
    {
        QVERIFY(TaskbarPreview::showWholeWindow(m_window->winId()));
    }

    void startsInFullScreenIfWanted()
    {
        QAction *settings = nullptr;
        for (QAction *action : m_window->actions()) {
            if (action->text() == "Einstellungen")
                settings = action;
        }
        QVERIFY(settings);
        settings->trigger();
        auto *dialog = m_window->findChild<SettingsDialog *>();
        QVERIFY(dialog);
        dialog->findChild<QCheckBox *>("startFullScreen")->setChecked(true);
        auto *design = dialog->findChild<QComboBox *>("design");
        design->setCurrentText("Dunkel");
        auto *accent = dialog->findChild<QComboBox *>("accent");
        QCOMPARE(accent->currentText(), "Rot");
        accent->setCurrentText("Gelb");
        dialog->findChild<QComboBox *>("language")->setCurrentText("English");
        dialog->accept();
        QCOMPARE(Settings::load().design, Settings::Design::Dark);
        QVERIFY(Theme::colors().window.lightness() < 60);
        QCOMPARE(Settings::load().accent, "#f2b705");
        QCOMPARE(Settings::load().language, Settings::Language::English);
        QCOMPARE(Theme::colors().accent, QColor("#f2b705"));
        QVERIFY(Theme::colors().onAccent.lightness() < 60); // white would be unreadable
        QCOMPARE(m_window->palette().highlight().color(), QColor("#f2b705"));
        QVERIFY(m_window->palette().window().color().lightness() < 60);
        Theme::apply(Settings::Design::Light);
        QVERIFY(Theme::colors().window.lightness() > 200);
        QVERIFY(!m_window->isFullScreen()); // only from the next start on

        m_window = std::make_unique<MainWindow>();
        m_window->start();
        QVERIFY(m_window->isFullScreen());
        QVERIFY(QTest::qWaitForWindowActive(m_window.get())); // shortcuts need the focus
        m_grid = m_window->findChild<GridView *>();
        QTRY_COMPARE(m_grid->size(), m_window->size());
        QTest::keyClick(m_grid, Qt::Key_Escape);
        QTRY_VERIFY(!m_window->isFullScreen());
        QVERIFY(tabs()->isVisible());

        // Without devices there is something to set up first.
        QFile::remove(DeviceStore::defaultPath());
        m_window = std::make_unique<MainWindow>();
        m_window->start();
        QVERIFY(!m_window->isFullScreen());
    }

    void doesNotSearchAtStart()
    {
        removeSettings();
        m_window = std::make_unique<MainWindow>();
        m_window->start();
        QTest::qWait(100);
        const auto buttons = m_window->findChildren<QPushButton *>();
        QVERIFY(std::ranges::any_of(
            buttons, [](auto *button) { return button->text() == "Suchen" && button->isEnabled(); }));
        const auto labels = m_window->findChildren<QLabel *>();
        QVERIFY(std::ranges::any_of(labels, [](auto *label) {
            return label->isVisible() && label->text().contains("Noch kein Gerät");
        }));
    }

    void otherScenesStayConnectedIfWanted()
    {
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        LiveView *view = m_grid->view(0);
        auto *bar = m_window->findChild<SceneBar *>();
        emit bar->addRequested();
        QVERIFY(m_grid->view(0) != view);
        tabs()->setCurrentIndex(0);
        QCOMPARE(m_grid->view(0), view);

        tabs()->setCurrentIndex(1);
        QTRY_VERIFY(view->player().state() != VlcPlayer::State::Idle);
        for (QAction *action : m_window->actions()) {
            if (action->text() == "Einstellungen")
                action->trigger();
        }
        auto *dialog = m_window->findChild<SettingsDialog *>();
        QVERIFY(dialog);
        dialog->findChild<QCheckBox *>("keepConnected")->setChecked(false);
        dialog->accept();
        QVERIFY(!Settings::load().keepConnected);
        QCOMPARE(view->player().state(), VlcPlayer::State::Idle);
    }

    void showsTheLoad()
    {
        auto *panel = m_window->findChild<LoadPanel *>();
        QVERIFY(panel && panel->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(panel->findChild<QLabel *>("cpu")->text().endsWith("%"), 15'000);
        QVERIFY(panel->findChild<QLabel *>("memory")->text().endsWith("B"));
        auto *streams = panel->findChild<QLabel *>("streams");
        QCOMPARE(streams->text(), "0");
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"}); // cannot be reached
        QVERIFY(streams->toolTip().contains("Noch ohne Bild: 1"));
        QCOMPARE(streams->text(), "0");
    }

    void playbackIsAModeOfItsOwn()
    {
        m_grid->setCamera(0, Camera{m_device, 1, "Tor"});
        QTRY_VERIFY(m_grid->view(0)->player().state() != VlcPlayer::State::Idle);
        auto *playback = m_window->findChild<PlaybackView *>();
        QVERIFY(!playback->isVisible());
        QTest::keyClick(m_grid, Qt::Key_W);
        QVERIFY(playback->isVisible() && !m_grid->isVisible());
        QVERIFY(playback->hasFocus());
        QVERIFY(!tabs()->isVisible());
        QCOMPARE(playback->camera()->name, "Tor");
        QVERIFY(m_grid->view(0)->player().state() != VlcPlayer::State::Idle); // stays connected
        QVERIFY(m_grid->view(0)->player().isMuted());

        // The next camera is chosen for the playback, not for the grid.
        QTest::keyClick(playback, Qt::Key_PageDown);
        QCOMPARE(playback->camera()->name, "Hof");
        QCOMPARE(m_grid->content().cameras[0]->name, "Tor");
        QTest::keyClick(playback, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(m_grid->layoutKind(), GridLayout::Four);
        QTest::keyClick(playback, Qt::Key_2, Qt::ControlModifier); // takes over the live cameras
        QCOMPARE(playback->layoutKind(), GridLayout::Four);
        QCOMPARE(playback->findChildren<LiveView *>().size(), 9);
        QTest::keyClick(playback, Qt::Key_5, Qt::ControlModifier); // not offered here
        QCOMPARE(playback->layoutKind(), GridLayout::Four);
        QTest::mouseDClick(playback->view(0), Qt::LeftButton);
        QVERIFY(playback->isEnlarged());
        QTRY_VERIFY(m_window->isFullScreen());
        QTest::keyClick(playback, Qt::Key_Escape);
        QVERIFY(!playback->isEnlarged());
        QTRY_VERIFY(!m_window->isFullScreen());

        QTest::keyClick(playback, Qt::Key_F);
        QTRY_VERIFY(m_window->isFullScreen());
        QTest::keyClick(playback, Qt::Key_Escape);
        QTRY_VERIFY(!m_window->isFullScreen());
        QVERIFY(!tabs()->isVisible());
        QTest::keyClick(playback, Qt::Key_L);
        QVERIFY(m_grid->isVisible() && tabs()->isVisible() && !playback->isVisible());
        QCOMPARE(m_grid->selectedCamera()->name, "Tor");
        QTest::keyClick(m_grid, Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(m_grid->layoutKind(), GridLayout::Single);
    }

    void messagesAreVisibleInFullScreen()
    {
        QTest::keyClick(m_grid, Qt::Key_F);
        QTRY_VERIFY(m_window->isFullScreen());
        QTest::keyClick(m_grid, Qt::Key_5, Qt::KeypadModifier);
        auto *banner = m_grid->view(0)->findChild<QLabel *>();
        QVERIFY(banner->isVisible());
        QVERIFY(banner->text().contains("Zifferntasten"));
    }

    void menuOffersCameras()
    {
        QContextMenuEvent event(QContextMenuEvent::Mouse, {20, 60}, m_grid->mapToGlobal(QPoint(20, 60)));
        QApplication::sendEvent(m_grid, &event);
        QMenu *cameras = nullptr;
        for (QMenu *menu : m_window->findChildren<QMenu *>()) {
            if (menu->title() == "Kamera wählen")
                cameras = menu;
        }
        QVERIFY(cameras);
        QMenu *recorder = cameras->actions().first()->menu();
        QVERIFY(recorder);
        recorder->actions().at(1)->trigger();
        QCOMPARE(m_grid->content().cameras[0]->name, "Hof");
        qobject_cast<QMenu *>(cameras->parentWidget())->close();
    }

private:
    static void removeSettings()
    {
        QFile::remove(DeviceStore::defaultPath());
        QFile::remove(SceneStore::defaultPath());
        QFile::remove(Settings::defaultPath());
    }
    QTabBar *tabs() const { return m_window->findChild<QTabBar *>(); }
    void restart()
    {
        m_window.reset();
        m_window = std::make_unique<MainWindow>();
        m_window->show();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        m_grid = m_window->findChild<GridView *>();
        m_grid->setFocus();
    }

    const Device m_device{.serialNumber = "SERIAL-001", .host = "127.0.0.1", .rtspPort = 1,
                          .title = "NVR"};
    std::unique_ptr<MainWindow> m_window;
    GridView *m_grid = nullptr;
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
