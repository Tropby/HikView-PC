#include "FakeCamera.h"
#include "storage/Json.h"
#include "ui/GridView.h"
#include "ui/LiveView.h"

#include <QApplication>
#include <QDropEvent>
#include <QJsonDocument>
#include <QMimeData>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>

#include <windows.h>

using State = VlcPlayer::State;
using Error = VlcPlayer::Error;

class TestGridView : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_server = std::make_unique<FakeCamera>();
        m_login = Credentials{"viewer", m_server->password};
        m_device = {.serialNumber = "SERIAL-001", .host = "127.0.0.1",
                    .rtspPort = m_server->serverPort(), .title = "NVR"};
        m_grid = std::make_unique<GridView>(
            [this](const Device &device) -> std::optional<GridView::Access> {
                if (!m_login || !device.isSameAs(m_device))
                    return std::nullopt;
                return GridView::Access{m_device, *m_login, m_channels};
            });
        connect(m_grid.get(), &GridView::loginRejected, this, [this] { m_login.reset(); });
        m_grid->resize(800, 600);
        m_grid->show();
    }
    void cleanup()
    {
        m_grid.reset();
        m_channels.clear();
    }

    // Sixteen tiles start at once, but an outdated password is only tried a single time.
    void wrongPasswordIsTriedOnceForTheWholeGrid()
    {
        m_login->password = "veraltet";
        m_grid->setContent(fullContent());
        QTRY_VERIFY_WITH_TIMEOUT(!m_login, 10'000);
        QTest::qWait(2500);
        QCOMPARE(m_server->badLogins, 1);
        for (int i = 0; i < 16; ++i)
            QVERIFY(m_grid->view(i)->statusText().contains("Anmeldung"));

        // After a new login everything starts again by itself.
        m_login = Credentials{"viewer", m_server->password};
        m_grid->refreshDevice(m_device);
        QTRY_VERIFY_WITH_TIMEOUT(m_server->goodLogins >= 16, 15'000);
        QCOMPARE(m_server->badLogins, 1);
    }

    void wrongPasswordIsTriedOnceForAllScenes()
    {
        m_login->password = "veraltet";
        m_grid->setContent(single(1), {fullContent()});
        QTRY_VERIFY_WITH_TIMEOUT(!m_login, 10'000);
        QTest::qWait(2500);
        QCOMPARE(m_server->badLogins, 1);
    }

    void changingTheSceneKeepsTheConnection()
    {
        m_server->silent = true; // stays in the state "connecting"
        GridContent four;
        four.cameras[0] = camera(1); // as sub stream, so this is another stream
        four.cameras[1] = camera(2);
        m_grid->setContent(single(1), {four});
        LiveView *view = m_grid->view(0);
        QTRY_COMPARE(m_server->methods.size(), 1);

        m_grid->setContent(four, {single(1)});
        QVERIFY(m_grid->view(0) != view);
        QVERIFY(!view->isVisible());
        QCOMPARE(view->player().state(), State::Connecting);
        LiveView *second = m_grid->view(1);
        m_grid->setContent(single(1), {four});
        QCOMPARE(m_grid->view(0), view);
        QVERIFY(view->isVisible());
        QCOMPARE(view->size(), m_grid->size());
        m_grid->setContent(four, {single(1)});
        QCOMPARE(m_grid->view(1), second);
        QTest::qWait(500);
        QCOMPARE(m_server->methods.size(), 1);

        m_grid->setBackground({}); // no longer wanted
        QCOMPARE(view->player().state(), State::Idle);
    }

    void swappingKeepsTheConnection()
    {
        m_grid->setCamera(0, camera(1));
        m_grid->setCamera(1, camera(2));
        LiveView *first = m_grid->view(0);
        LiveView *second = m_grid->view(1);
        const QRect area = second->geometry();
        m_grid->swapCameras(0, 1);
        QCOMPARE(m_grid->view(1), first);
        QCOMPARE(m_grid->view(0), second);
        QCOMPARE(first->geometry(), area);
    }

    void suspendingClosesAndRestoresTheStreams()
    {
        m_server->silent = true;
        m_grid->setContent(single(1), {single(2)});
        QTRY_COMPARE(m_server->methods.size(), 1);
        m_grid->setSuspended(true);
        for (LiveView *view : m_grid->findChildren<LiveView *>())
            QCOMPARE(view->player().state(), State::Idle);
        QCOMPARE(m_grid->content().cameras[0]->channel, 1);
        m_grid->setSuspended(false);
        QTRY_COMPARE(m_server->methods.size(), 2);
    }

    void showsTheQuality()
    {
        m_grid->setLayout(GridLayout::OnePlusFive);
        QCOMPARE(m_grid->qualityText(0), "HQ");
        QCOMPARE(m_grid->qualityText(5), "LQ");
        m_grid->setLayout(GridLayout::OnePlusSeven);
        QCOMPARE(m_grid->qualityText(0), "HQ");
        QCOMPARE(m_grid->qualityText(1), "LQ");
        m_grid->select(1);
        m_grid->setSubStream(false);
        QCOMPARE(m_grid->qualityText(1), "HQ");
    }

    void smallTilesUseSubStreams()
    {
        m_grid->setLayout(GridLayout::OnePlusSeven);
        m_grid->setCamera(0, camera(1));
        QVERIFY(!m_grid->usesSubStream()); // the large tile
        m_grid->select(3);
        QVERIFY(m_grid->usesSubStream());
        m_grid->setSubStream(false);
        QVERIFY(!m_grid->usesSubStream());
        m_grid->setCamera(3, camera(2)); // the choice belonged to the previous camera
        QVERIFY(m_grid->usesSubStream());
        m_grid->setEnlarged(true);
        QVERIFY(!m_grid->usesSubStream());
        m_grid->setEnlarged(false);
        m_grid->setLayout(GridLayout::Single);
        QVERIFY(!m_grid->usesSubStream());
    }

    void enlargedTileCanBrowseWithoutChangingTheGrid()
    {
        m_grid->setCamera(1, camera(5));
        m_grid->select(1);
        QSignalSpy saved(m_grid.get(), &GridView::contentChanged);
        m_grid->setEnlarged(true);
        QCOMPARE(m_grid->view(1)->size(), m_grid->size());
        QVERIFY(!m_grid->view(0)->isVisible());
        m_grid->setCamera(1, camera(6));
        QCOMPARE(m_grid->selectedCamera()->channel, 6);
        QCOMPARE(m_grid->content().cameras[1]->channel, 5);
        m_grid->setEnlarged(false);
        QCOMPARE(m_grid->selectedCamera()->channel, 5);
        QCOMPARE(saved.count(), 0);
        QVERIFY(m_grid->view(0)->isVisible());
    }

    void smallerLayoutKeepsTheAssignment()
    {
        m_grid->setContent(fullContent());
        m_grid->select(15);
        m_grid->setLayout(GridLayout::Four);
        QCOMPARE(m_grid->selected(), 3);
        QCOMPARE(m_grid->view(15)->player().state(), State::Idle);
        QCOMPARE(m_grid->content().cameras[15]->channel, 16);
    }

    void camerasAreDroppedAndSwapped()
    {
        QMimeData fromList;
        fromList.setData(GridView::cameraMimeType(),
                         QJsonDocument(Json::fromCamera(camera(7))).toJson());
        drop(fromList, {700, 500});
        QCOMPARE(m_grid->content().cameras[3]->channel, 7);
        QCOMPARE(m_grid->selected(), 3);

        m_grid->setCamera(0, camera(1));
        QMimeData fromTile;
        fromTile.setData(GridView::tileMimeType(), "3");
        drop(fromTile, {100, 100});
        QCOMPARE(m_grid->content().cameras[0]->channel, 7);
        QCOMPARE(m_grid->content().cameras[3]->channel, 1);

        for (const char *garbage : {"", "{}", "99", "-1"}) {
            QMimeData data;
            data.setData(*garbage == '{' ? GridView::cameraMimeType() : GridView::tileMimeType(), garbage);
            if (*garbage)
                drop(data, {100, 500});
        }
        QVERIFY(!m_grid->content().cameras[2]);
    }

    void keyboardAndMouse()
    {
        m_grid->setLayout(GridLayout::OnePlusSeven);
        QTest::keyClick(m_grid.get(), Qt::Key_Right);
        QCOMPARE(m_grid->selected(), 1);
        QTest::keyClick(m_grid.get(), Qt::Key_Up); // edge
        QCOMPARE(m_grid->selected(), 1);
        QTest::keyClick(m_grid.get(), Qt::Key_Left);
        QCOMPARE(m_grid->selected(), 0);
        QTest::keyClick(m_grid.get(), Qt::Key_Down);
        QCOMPARE(m_grid->selected(), 4);

        QSignalSpy activated(m_grid.get(), &GridView::activated);
        QTest::mouseClick(m_grid->view(7), Qt::LeftButton); // passes through the video
        QCOMPARE(m_grid->selected(), 7);
        QTest::mouseDClick(m_grid->view(7), Qt::LeftButton);
        QTest::keyClick(m_grid.get(), Qt::Key_Return);
        QCOMPARE(activated.count(), 2);

        m_grid->setCamera(7, camera(1));
        QTest::keyClick(m_grid.get(), Qt::Key_Delete);
        QVERIFY(!m_grid->content().cameras[7]);
    }

    void zoomFollowsTheCamera()
    {
        m_grid->setLayout(GridLayout::Four);
        m_grid->fill({camera(1), camera(2)});
        m_grid->view(0)->setZoom({4, {0.25, 0.25}});
        QVERIFY(m_grid->isZoomed());
        const LiveView *small = m_grid->view(0);
        m_grid->setEnlarged(true); // main instead of sub stream
        QVERIFY(m_grid->view(0) != small);
        QCOMPARE(m_grid->view(0)->zoom().factor, 4);
        QVERIFY(!small->isZoomed());
        m_grid->setCamera(0, camera(3));
        QVERIFY(!m_grid->isZoomed());
        m_grid->setEnlarged(false);
        QVERIFY(!m_grid->isZoomed());

        m_grid->view(0)->setZoom({2, {0.5, 0.5}});
        m_grid->swapCameras(0, 1);
        QVERIFY(!m_grid->isZoomed());
    }

    // The video is a native window. One that stays behind would show the wrong camera.
    void videoMovesWithItsTile()
    {
        QWidget window;
        m_grid->setParent(&window);
        const auto release = qScopeGuard([this] { m_grid->setParent(nullptr); });
        m_grid->move(0, 0);
        window.resize(1000, 700);
        window.show();
        m_grid->show();
        m_grid->setLayout(GridLayout::OnePlusSeven);
        LiveView *view = m_grid->view(1);
        QWidget video(view); // like the one of a stream
        video.setAttribute(Qt::WA_NativeWindow);
        video.setAttribute(Qt::WA_DontCreateNativeAncestors); // the view has to be native already
        video.setGeometry(view->rect());
        video.show();
        const auto inPlace = [&] {
            RECT area;
            GetWindowRect(reinterpret_cast<HWND>(video.winId()), &area);
            const QPoint wanted = view->mapToGlobal(QPoint()) * video.devicePixelRatio();
            return (QPoint(area.left, area.top) - wanted).manhattanLength() <= 2;
        };
        QVERIFY(inPlace());
        const QSize size = view->size();
        m_grid->setLayout(GridLayout::Sixteen);
        QCOMPARE(view->size(), size); // moved only
        QVERIFY(inPlace());
        m_grid->move(50, 40);
        QVERIFY(inPlace());
    }

    void onlyTheSelectedTileIsAudible()
    {
        QVERIFY(m_grid->view(0)->player().isMuted());
        m_grid->setSound(true);
        QVERIFY(!m_grid->view(0)->player().isMuted());
        m_grid->select(2);
        QVERIFY(m_grid->view(0)->player().isMuted());
        QVERIFY(!m_grid->view(2)->player().isMuted());
    }

    void followsDeviceChanges()
    {
        m_grid->setCamera(0, camera(1));
        FakeCamera moved;
        m_device.rtspPort = moved.serverPort();
        m_channels = {{1, "Neuer Name"}};
        m_grid->refreshDevice(m_device);
        QCOMPARE(m_grid->selectedCamera()->name, "Neuer Name");
        QTRY_VERIFY_WITH_TIMEOUT(!moved.methods.isEmpty(), 10'000);
        m_grid->removeDevice(m_device);
        QVERIFY(!m_grid->content().cameras[0]);
        QCOMPARE(m_grid->view(0)->player().state(), State::Idle);
    }

    void fillsTiles()
    {
        m_grid->setCamera(3, camera(16));
        m_grid->fill({camera(1), camera(2)});
        QCOMPARE(m_grid->content().cameras[1]->channel, 2);
        QCOMPARE(m_grid->content().cameras[3]->channel, 16);
        m_grid->fill({camera(1), camera(2), camera(3), camera(4), camera(5)});
        QVERIFY(!m_grid->content().cameras[4]);
    }

private:
    Camera camera(int channel) const { return {m_device, channel, QString("K%1").arg(channel)}; }
    GridContent single(int channel) const
    {
        GridContent content;
        content.layout = GridLayout::Single;
        content.cameras[0] = camera(channel);
        return content;
    }
    GridContent fullContent() const
    {
        GridContent content;
        content.layout = GridLayout::Sixteen;
        for (int i = 0; i < maxTiles; ++i)
            content.cameras[i] = camera(i + 1);
        return content;
    }
    void drop(const QMimeData &data, const QPoint &position)
    {
        QDragEnterEvent enter(position, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton, {});
        QApplication::sendEvent(m_grid.get(), &enter);
        QVERIFY(enter.isAccepted());
        QDropEvent event(position, Qt::CopyAction | Qt::MoveAction, &data, Qt::LeftButton, {});
        QApplication::sendEvent(m_grid.get(), &event);
    }

    std::unique_ptr<FakeCamera> m_server;
    std::unique_ptr<GridView> m_grid;
    std::optional<Credentials> m_login;
    Device m_device;
    QList<Channel> m_channels;
};

QTEST_MAIN(TestGridView)
#include "tst_gridview.moc"
