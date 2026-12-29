#include "FakeCamera.h"
#include "FakeDevice.h"
#include "isapi/RecordingSearch.h"
#include "ui/LiveView.h"
#include "player/VlcRecorder.h"
#include "ui/PlaybackView.h"
#include "ui/Timeline.h"

#include <QComboBox>
#include <QDateEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

using Error = RecordingSearch::Error;
using State = VlcPlayer::State;

namespace {

QDateTime at(const QString &text) { return Recordings::parseTime(text); }

} // namespace

class TestPlayback : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_web = std::make_unique<FakeDevice>();
        m_rtsp = std::make_unique<FakeCamera>();
        m_rtsp->silent = true; // stays in the state "connecting"
        m_device = {.serialNumber = "SERIAL-001", .host = "127.0.0.1",
                    .httpPort = m_web->serverPort(), .rtspPort = m_rtsp->serverPort(),
                    .title = "NVR"};
        m_login = Credentials{m_web->user, m_web->password};
    }

    void timesAreThoseOfTheRecorder()
    {
        const QDateTime time = at("2026-03-29T02:30:00Z"); // does not exist in German local time
        QCOMPARE(Recordings::formatTime(time), "2026-03-29T02:30:00Z");
        QCOMPARE(at("2026-03-29T02:30:00+01:00"), time);
        QVERIFY(!at("unsinn").isValid());
    }

    void recordingsAreCutAndJoined()
    {
        const QDateTime day = at("2026-12-28T00:00:00Z");
        const auto cut = Recordings::within(
            {{at("2026-12-28T10:00:00Z"), at("2026-12-28T11:00:00Z")},
             {at("2026-12-27T23:00:00Z"), at("2026-12-28T01:00:00Z")},
             {at("2026-12-28T11:00:01Z"), at("2026-12-28T12:00:00Z")},
             {at("2026-12-28T10:00:00Z"), at("2026-12-28T11:00:00Z")},
             {at("2026-12-26T10:00:00Z"), at("2026-12-26T11:00:00Z")},
             {{}, at("2026-12-28T11:00:00Z")}},
            day, day.addDays(1));
        QCOMPARE(cut.size(), 3);
        QCOMPARE(cut.first().start, day);
        const auto blocks = Recordings::joined(cut);
        QCOMPARE(blocks.size(), 2);
        QCOMPARE(blocks.last().start, at("2026-12-28T10:00:00Z"));
        QCOMPARE(blocks.last().end, at("2026-12-28T12:00:00Z"));
    }

    void addressOfARecording()
    {
        const auto from = at("2026-12-28T08:01:02Z");
        const auto address = [&](const QString &example) {
            return Recordings::source(m_device, 3, *m_login, from, from.addSecs(60), example);
        };
        QCOMPARE(address({}).url.path(), "/Streaming/tracks/301");
        QCOMPARE(address({}).url.query(), "starttime=20261228T080102Z&endtime=20261228T080202Z");
        QCOMPARE(address("rtsp://x/?starttime=2026-12-28T00:00:00Z&endtime=x").url.query(),
                 "starttime=2026-12-28T08:01:02Z&endtime=2026-12-28T08:02:02Z");
        QVERIFY(!address({}).url.toString().contains(m_login->user));
    }

    void searchReadsAllPages()
    {
        m_web->answers = {FakeDevice::found({"2026-12-28T00:00:00Z 2026-12-28T01:00:00Z timing",
                                             "2026-12-28T01:00:00Z 2026-12-28T02:00:00Z motion"}, "MORE"),
                          FakeDevice::found({"2026-12-28T01:00:00Z 2026-12-28T02:00:00Z motion",
                                             "2026-12-28T03:00:00Z 2026-12-28T04:00:00Z timing"})};
        const auto [error, found] = search();
        QCOMPARE(error, Error::None);
        QCOMPARE(found.size(), 3);
        QVERIFY(!found.at(0).event && found.at(1).event);
        QVERIFY(found.at(0).uri.contains("&endtime="));
        QCOMPARE(m_web->requests, QStringList(2, "POST /ISAPI/ContentMgmt/search"));
        QVERIFY(m_web->contents.at(0).contains("<trackID>201</trackID>"));
        QVERIFY(m_web->contents.at(0).contains("<startTime>2026-12-28T00:00:00Z</startTime>"));
        QVERIFY(m_web->contents.at(1).contains("<startTime>2026-12-28T02:00:00Z</startTime>"));
    }

    void searchEndsEvenIfTheDeviceAlwaysOffersMore()
    {
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T00:00:00Z 2026-12-28T01:00:00Z timing"}, "MORE");
        QCOMPARE(search().second.size(), 1);
        QCOMPARE(m_web->requests.size(), 2);
    }

    void searchReportsProblems()
    {
        m_web->documents[m_path] = FakeDevice::found({}, "NO MATCHES");
        QCOMPARE(search().first, Error::None);
        m_web->documents[m_path] = "<html/>";
        QCOMPARE(search().first, Error::UnexpectedReply);
        m_web->statuses[m_path] = "403 Forbidden";
        QCOMPARE(search().first, Error::NotAllowed);
        m_web->documents.clear();
        m_web->statuses.clear();
        QCOMPARE(search().first, Error::NotSupported);
        m_login->password = "falsch";
        QCOMPARE(search().first, Error::LoginRejected);
        QCOMPARE(m_web->badLogins, 1);
        m_web->close();
        QCOMPARE(search().first, Error::Unreachable);
    }

    void playsJumpsAndPauses()
    {
        createView();
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing",
                               "2026-12-28T10:00:00Z 2026-12-28T11:00:00Z motion"});
        m_view->setActive(true);
        QVERIFY(m_web->requests.isEmpty()); // nothing chosen yet
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QTRY_VERIFY(player().isPlaying());
        QCOMPARE(player().position(), at("2026-12-28T10:55:00Z")); // the last five minutes
        QTRY_COMPARE(m_view->view()->player().state(), State::Connecting);
        QTRY_COMPARE(m_rtsp->methods.size(), 1);

        QTest::keyClick(m_view.get(), Qt::Key_Left);
        QTest::keyClick(m_view.get(), Qt::Key_Left, Qt::ShiftModifier);
        QCOMPARE(player().position(), at("2026-12-28T10:53:50Z"));
        QTRY_COMPARE(m_rtsp->methods.size(), 2); // two jumps, one stream
        QTest::qWait(400);
        QCOMPARE(m_rtsp->methods.size(), 2);

        // Gaps are skipped in both directions.
        auto *timeline = m_view->findChild<Timeline *>();
        emit timeline->timeChosen(at("2026-12-28T09:30:00Z"));
        QCOMPARE(player().position(), at("2026-12-28T10:00:00Z"));
        QTest::keyClick(m_view.get(), Qt::Key_Left);
        QCOMPARE(player().position(), at("2026-12-28T08:59:50Z"));
        QTest::keyClick(m_view.get(), Qt::Key_Right);
        QCOMPARE(player().position(), at("2026-12-28T10:00:00Z"));

        QTest::keyClick(m_view.get(), Qt::Key_Space);
        QVERIFY(!player().isPlaying());
        QCOMPARE(m_view->view()->player().state(), State::Idle);
        QTest::keyClick(m_view.get(), Qt::Key_Space);
        QVERIFY(player().isPlaying());

        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        QCOMPARE(player().rate(), 4.0);
        QTest::keyClick(m_view.get(), Qt::Key_Minus);
        QCOMPARE(player().rate(), 2.0);

        // Leaving the mode stops the stream, coming back goes on.
        m_view->setActive(false);
        QCOMPARE(m_view->view()->player().state(), State::Idle);
        m_view->setActive(true);
        QVERIFY(player().isPlaying());
        QCOMPARE(m_web->requests.size(), 1);
    }

    void otherDaysAndCamerasKeepTheTimeOfDay()
    {
        createView();
        m_view->setActive(true);
        m_web->answers = {FakeDevice::found({"2026-12-28T00:00:00Z 2026-12-28T23:59:59Z timing"}),
                          FakeDevice::found({"2026-12-27T00:00:00Z 2026-12-27T23:59:59Z timing"}),
                          FakeDevice::found({}, "NO MATCHES")};
        m_view->setCamera(Camera{m_device, 1, "Tor"});
        QTRY_VERIFY(player().isPlaying());
        emit m_view->findChild<Timeline *>()->timeChosen(at("2026-12-28T14:00:00Z"));
        QTest::keyClick(m_view.get(), Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(m_view->day(), QDate(2026, 12, 27));
        QTRY_VERIFY(player().isPlaying());
        QCOMPARE(player().position(), at("2026-12-27T14:00:00Z"));

        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QVERIFY(!player().isPlaying());
        QTRY_VERIFY(m_view->view()->statusText().contains("keine Aufnahmen"));
        QVERIFY(!m_view->findChild<QPushButton *>("play")->isEnabled());
        QTest::keyClick(m_view.get(), Qt::Key_Space);
        QTest::keyClick(m_view.get(), Qt::Key_Left);
        QVERIFY(!player().isPlaying());
    }

    void wrongLoginIsTriedOnce()
    {
        createView();
        QSignalSpy rejected(m_view.get(), &PlaybackView::loginRejected);
        connect(m_view.get(), &PlaybackView::loginRejected, this, [this] { m_login.reset(); });
        m_login->password = "falsch";
        m_view->setActive(true);
        m_view->setCamera(Camera{m_device, 1, "Tor"});
        QTRY_COMPARE(rejected.count(), 1);
        m_view->refreshDevice(m_device);
        QVERIFY(m_view->view()->statusText().contains("Anmeldung"));
        QTest::qWait(300);
        QCOMPARE(m_web->badLogins, 1);
    }

    void severalCamerasShareOneClock()
    {
        createView();
        m_view->setActive(true);
        m_web->answers = {FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing",
                                             "2026-12-28T12:00:00Z 2026-12-28T13:00:00Z timing"}),
                          FakeDevice::found({"2026-12-28T08:30:00Z 2026-12-28T10:00:00Z timing"}),
                          FakeDevice::found({}, "NO MATCHES")};
        m_view->setCamera(camera(1));
        QTRY_VERIFY(player().isPlaying());
        m_view->setLayout(GridLayout::Four, {camera(1), camera(2), camera(3)});
        QTRY_COMPARE(m_web->requests.size(), 3);
        QTRY_VERIFY(m_view->view(2)->statusText().contains("keine Aufnahmen"));
        QVERIFY(m_view->view(3)->statusText().contains("Kamera hierher"));
        QVERIFY(player().isPlaying()); // the first one was not disturbed

        auto *timeline = m_view->findChild<Timeline *>();
        emit timeline->timeChosen(at("2026-12-28T08:10:00Z"));
        QTRY_VERIFY(m_view->view(1)->statusText().contains("Keine Aufnahme zu dieser Zeit"));
        QTRY_COMPARE(m_view->view(0)->player().state(), State::Connecting);
        // Only the second camera has something here.
        emit timeline->timeChosen(at("2026-12-28T09:30:00Z"));
        QCOMPARE(player().position(), at("2026-12-28T09:30:00Z"));
        QTRY_COMPARE(m_view->view(1)->player().state(), State::Connecting);
        QCOMPARE(m_view->view(0)->player().state(), State::Idle);
        // And here nobody has.
        emit timeline->timeChosen(at("2026-12-28T10:30:00Z"));
        QCOMPARE(player().position(), at("2026-12-28T12:00:00Z"));

        QTest::keyClick(m_view.get(), Qt::Key_Tab);
        QCOMPARE(m_view->camera()->channel, 2);
        m_view->setEnlarged(true);
        QVERIFY(m_view->view(1)->isVisible() && !m_view->view(0)->isVisible());
        m_view->setEnlarged(false);
        QTest::keyClick(m_view.get(), Qt::Key_Delete);
        QVERIFY(!m_view->camera());

        // The selected camera survives a smaller grid.
        m_view->showCamera(camera(3));
        QCOMPARE(m_view->camera()->channel, 3);
        m_view->setLayout(GridLayout::Single);
        QCOMPARE(m_view->camera()->channel, 3);
    }

    void wrongLoginIsTriedOnceByTheWholeGrid()
    {
        createView();
        connect(m_view.get(), &PlaybackView::loginRejected, this, [this] { m_login.reset(); });
        m_view->setLayout(GridLayout::Nine);
        m_login->password = "falsch";
        QList<Camera> cameras;
        for (int i = 1; i <= 9; ++i)
            cameras.append(camera(i));
        m_view->fill(cameras);
        m_view->setActive(true);
        QTRY_VERIFY(!m_login);
        QTest::qWait(500);
        QCOMPARE(m_web->badLogins, 1);
        for (int i = 0; i < 9; ++i)
            QVERIFY(m_view->view(i)->statusText().contains("Anmeldung"));
    }

    // The web server accepts the login but the stream does not, for example because of a
    // different kind of authentication.
    void rejectedStreamIsTriedOnceByTheWholeGrid()
    {
        createView();
        QSignalSpy rejected(m_view.get(), &PlaybackView::loginRejected);
        m_rtsp->silent = false;
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing"});
        m_view->setLayout(GridLayout::Four);
        m_view->fill({camera(1), camera(2), camera(3), camera(4)});
        m_view->setActive(true);
        QTRY_COMPARE_WITH_TIMEOUT(rejected.count(), 1, 10'000);
        QTest::qWait(1000);
        QCOMPARE(m_rtsp->badLogins, 1);
        QVERIFY(!player().isPlaying());
    }

    void exportIsSplitAtGaps()
    {
        createView();
        m_view->setActive(true);
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing",
                               "2026-12-28T10:00:00Z 2026-12-28T11:00:00Z timing"});
        m_view->setCamera(camera(2));
        QTRY_VERIFY(player().isPlaying());
        emit m_view->findChild<Timeline *>()->timeChosen(at("2026-12-28T08:30:00Z"));
        QTest::keyClick(m_view.get(), Qt::Key_I);
        QVERIFY(m_view->findChild<QWidget *>("exportBar")->isVisible());
        QTemporaryDir folder;
        const auto jobs = [&] { return m_view->exportJobs(folder.filePath("Hof.mp4")); };
        QCOMPARE(jobs().size(), 1);
        QCOMPARE(jobs().first().from, at("2026-12-28T08:30:00Z"));
        QCOMPARE(jobs().first().to, at("2026-12-28T08:30:30Z"));

        QFile taken(folder.filePath("Hof (2).mp4"));
        QVERIFY(taken.open(QIODevice::WriteOnly));
        m_view->setRange(at("2026-12-28T08:30:00Z"), at("2026-12-28T10:05:00Z"));
        const auto both = jobs();
        QCOMPARE(both.size(), 2);
        QCOMPARE(both.at(0).to, at("2026-12-28T09:00:00Z"));
        QCOMPARE(both.at(1).from, at("2026-12-28T10:00:00Z"));
        QCOMPARE(both.at(0).file, folder.filePath("Hof.mp4"));
        QCOMPARE(both.at(1).file, folder.filePath("Hof (3).mp4")); // (2) is taken
        QCOMPARE(both.at(1).camera.channel, 2);
        // With the suggested name every file tells its own time.
        const auto named = m_view->exportJobs(folder.filePath("K2 2026-12-28T08-30-00--09-00-00.mp4"));
        QCOMPARE(named.size(), 2);
        QCOMPARE(named.at(1).file, folder.filePath("K2 2026-12-28T10-00-00--10-05-00.mp4"));
        QCOMPARE(PlaybackView::exportName({m_device, 3, "Tor/Hof: \"A\""}, both.at(0).from, both.at(0).to),
                 "Tor_Hof_ _A_ 2026-12-28T08-30-00--09-00-00.mp4");
        QCOMPARE(PlaybackView::exportName({m_device, 3}, both.at(0).from, both.at(0).to),
                 "Kanal 3 2026-12-28T08-30-00--09-00-00.mp4");

        m_view->setRange(at("2026-12-28T09:10:00Z"), at("2026-12-28T09:20:00Z"));
        QVERIFY(jobs().isEmpty());
        QTest::keyClick(m_view.get(), Qt::Key_E);
        QVERIFY(!m_view->findChild<QWidget *>("exportBar")->isVisible());
    }

    void failedExportLeavesNoFile()
    {
        QTemporaryDir folder;
        QFile old(folder.filePath("alt.mp4"));
        QVERIFY(old.open(QIODevice::WriteOnly) && old.write("alt") == 3);
        old.close();
        const auto record = [&](const Credentials &login, const QString &file) {
            VlcRecorder recorder(m_device.stream(1, false, login), std::chrono::seconds(5), file);
            QSignalSpy finished(&recorder, &VlcRecorder::finished);
            recorder.start();
            [&] { QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 20'000); }();
            return finished.value(0).value(0).value<VlcRecorder::Error>();
        };
        m_rtsp->silent = false; // answers with 404 after the login
        QCOMPARE(record({"viewer", m_rtsp->password}, old.fileName()), VlcRecorder::Error::NoData);
        QCOMPARE(m_rtsp->badLogins, 0);
        QCOMPARE(record({"viewer", "falsch"}, old.fileName()), VlcRecorder::Error::LoginRejected);
        QCOMPARE(m_rtsp->badLogins, 1);
        QCOMPARE(record({"viewer", "falsch"}, folder.filePath("fehlt/x.mp4")),
                 VlcRecorder::Error::CannotWrite);
        QCOMPARE(QDir(folder.path()).entryList(QDir::Files), QStringList{"alt.mp4"});
        QCOMPARE(QFileInfo(old).size(), 3);
    }

    void exportDownloadsOrRecords()
    {
        QTemporaryDir folder;
        const QString file = folder.filePath("Tür's.mp4");
        m_rtsp->password = m_web->password;
        const auto run = [&](const QString &password) {
            const QDateTime from = at("2026-12-28T08:00:00Z");
            Exporter exporter({camera(1), from, from.addSecs(20), {}, file}, m_device,
                              {m_web->user, password});
            QSignalSpy finished(&exporter, &Exporter::finished);
            exporter.start();
            [&] { QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 20'000); }();
            return finished.value(0).value(0).value<VlcRecorder::Error>();
        };
        m_web->documents["/ISAPI/ContentMgmt/download"] = FakeDevice::programStream(20);
        QCOMPARE(run(m_web->password), VlcRecorder::Error::None);
        QCOMPARE(QDir(folder.path()).entryList(QDir::Files), QStringList{"Tür's.mp4"});
        QVERIFY(QFileInfo(file).size() > 20'000); // with the sound
        QCOMPARE(m_rtsp->methods.size(), 0);

        QVERIFY(QFile::remove(file));
        QCOMPARE(run("falsch"), VlcRecorder::Error::LoginRejected);
        QCOMPARE(m_rtsp->methods.size(), 0); // not tried a second time

        m_web->documents.clear();
        m_rtsp->silent = false; // answers with 404 after the login
        QCOMPARE(run(m_web->password), VlcRecorder::Error::NoData);
        QVERIFY(m_rtsp->methods.size() > 0);
        QVERIFY(QDir(folder.path()).entryList(QDir::Files).isEmpty());
    }

    void timelineShowsAndChooses()
    {
        Timeline timeline;
        timeline.resize(1000, 70);
        timeline.show();
        const QDateTime day = at("2026-12-28T00:00:00Z");
        timeline.setDay(day);
        QCOMPARE(timeline.timeAt(500), day.addSecs(12 * 3600));
        QSignalSpy chosen(&timeline, &Timeline::timeChosen);
        QTest::mouseClick(&timeline, Qt::LeftButton, {}, {255, 30});
        QCOMPARE(chosen.first().first().toDateTime(), day.addSecs(6 * 3600));

        // Zooming keeps the moment below the mouse, dragging then moves and does not choose.
        const QPointF mouse(500, 30);
        QWheelEvent wheel(mouse, timeline.mapToGlobal(mouse), {}, {0, 120 * 8}, {}, {},
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(&timeline, &wheel);
        QVERIFY(qAbs(timeline.timeAt(500).secsTo(day.addSecs(12 * 3600))) <= 1);
        QVERIFY(timeline.timeAt(10) > day.addSecs(10 * 3600));
        const QDateTime left = timeline.timeAt(10);
        QTest::mousePress(&timeline, Qt::LeftButton, {}, {500, 30});
        QTest::mouseMove(&timeline, {700, 30});
        QTest::mouseRelease(&timeline, Qt::LeftButton, {}, {700, 30});
        QCOMPARE(chosen.count(), 1);
        QVERIFY(timeline.timeAt(10) < left);

        // The edges of a period can be dragged, but not across each other.
        timeline.setRange(day.addSecs(12 * 3600), day.addSecs(12 * 3600 + 600));
        QSignalSpy range(&timeline, &Timeline::rangeChanged);
        const auto x = [&](int seconds) { return QPoint(qRound(timeline.xOf(day.addSecs(seconds))), 30); };
        QTest::mousePress(&timeline, Qt::LeftButton, {}, x(12 * 3600));
        QTest::mouseMove(&timeline, x(12 * 3600 + 300));
        QTest::mouseMove(&timeline, x(12 * 3600 + 900));
        QTest::mouseRelease(&timeline, Qt::LeftButton, {}, x(12 * 3600 + 900));
        QCOMPARE(range.last().at(0).toDateTime(), day.addSecs(12 * 3600 + 599));
        QCOMPARE(range.last().at(1).toDateTime(), day.addSecs(12 * 3600 + 600));
        QCOMPARE(chosen.count(), 1);
    }

    void cleanup() { m_view.reset(); }

private:
    std::pair<Error, QList<Recording>> search()
    {
        const QDateTime day = at("2026-12-28T00:00:00Z");
        RecordingSearch search(m_device, *m_login, 2, day, day.addDays(1));
        std::optional<std::pair<Error, QList<Recording>>> result;
        connect(&search, &RecordingSearch::finished, this,
                [&](Error error, const QList<Recording> &found) { result = {error, found}; });
        search.start();
        [&] { QTRY_VERIFY_WITH_TIMEOUT(result, 10'000); }();
        return result.value_or(std::pair{Error::Unreachable, QList<Recording>()});
    }
    void createView()
    {
        m_view = std::make_unique<PlaybackView>(
            [this](const Device &device) -> std::optional<GridView::Access> {
                if (!m_login || !device.isSameAs(m_device))
                    return std::nullopt;
                return GridView::Access{m_device, *m_login, {}};
            });
        m_view->resize(900, 600);
        m_view->show();
        m_view->showDay(QDate(2026, 12, 28));
    }
    Camera camera(int channel) const { return {m_device, channel, QString("K%1").arg(channel)}; }
    const PlaybackGroup &player() const { return m_view->player(); }

    const QString m_path = "/ISAPI/ContentMgmt/search";
    std::unique_ptr<FakeDevice> m_web;
    std::unique_ptr<FakeCamera> m_rtsp;
    std::unique_ptr<PlaybackView> m_view;
    std::optional<Credentials> m_login;
    Device m_device;
};

QTEST_MAIN(TestPlayback)
#include "tst_playback.moc"
