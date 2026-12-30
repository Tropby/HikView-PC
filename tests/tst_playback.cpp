#include "FakeCamera.h"
#include "FakeDevice.h"
#include "player/SpeedRelay.h"
#include "isapi/RecordingSearch.h"
#include "ui/LiveView.h"
#include "player/VlcRecorder.h"
#include "ui/PlaybackView.h"
#include "ui/Screenshot.h"
#include "ui/TimeField.h"
#include "ui/Timeline.h"

#include <QComboBox>
#include <QDateEdit>
#include <QNetworkProxy>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <QTimeZone>
#include <QWheelEvent>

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

    void readsTypedTimes_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QTime>("time");
        QTest::newRow("colon") << QString("14:35") << QTime(14, 35);
        QTest::newRow("seconds") << QString(" 14:35:20 ") << QTime(14, 35, 20);
        QTest::newRow("dot") << QString("9.05") << QTime(9, 5);
        QTest::newRow("number pad") << QString("9,05,30") << QTime(9, 5, 30);
        QTest::newRow("digits") << QString("1435") << QTime(14, 35);
        QTest::newRow("three digits") << QString("935") << QTime(9, 35);
        QTest::newRow("all digits") << QString("143520") << QTime(14, 35, 20);
        QTest::newRow("hour") << QString("7") << QTime(7, 0);
        QTest::newRow("too late") << QString("24:00") << QTime();
        QTest::newRow("minutes") << QString("1275") << QTime();
        QTest::newRow("unfinished") << QString("14:") << QTime();
        QTest::newRow("empty") << QString() << QTime();
    }
    void readsTypedTimes()
    {
        QFETCH(QString, text);
        QTEST(TimeField::parse(text), "time");
    }

    void jumpsToTypedTime()
    {
        createView();
        auto *field = m_view->findChild<TimeField *>();
        QVERIFY(!field->isEnabled());
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing",
                               "2026-12-28T10:00:00Z 2026-12-28T11:00:00Z motion"});
        m_view->setActive(true);
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QTRY_VERIFY(player().isPlaying());
        QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
        QCOMPARE(field->text(), "10:55:00");
        QSignalSpy activated(m_view.get(), &PlaybackView::activated);
        const auto type = [&](const QString &text) {
            m_view->setFocus();
            QTest::keyClick(m_view.get(), Qt::Key_T);
            QVERIFY(field->hasFocus());
            QTest::keyClicks(field, text);
            QCOMPARE(field->text(), text);
            QTest::keyClick(field, Qt::Key_Return);
        };
        type("0830");
        QCOMPARE(player().position(), at("2026-12-28T08:30:00Z"));
        QCOMPARE(field->text(), "08:30:00");
        QVERIFY(m_view->hasFocus());

        type("9:30"); // in a gap
        QCOMPARE(player().position(), at("2026-12-28T10:00:00Z"));
        type("12"); // after the last one
        QCOMPARE(player().position(), at("2026-12-28T10:00:00Z"));
        QCOMPARE(m_view->day(), QDate(2026, 12, 28));
        QVERIFY(player().isPlaying());

        type("99"); // stays there to be corrected
        QVERIFY(field->hasFocus());
        QCOMPARE(field->selectedText(), "99");
        emit m_view->findChild<Timeline *>()->timeChosen(at("2026-12-28T08:10:00Z")); // takes the focus
        QCOMPARE(field->text(), "08:10:00");

        QTest::mouseClick(field, Qt::LeftButton);
        QCOMPARE(field->selectedText(), "08:10:00");
        QTest::keyClicks(field, "1x0"); // no letters
        QCOMPARE(field->text(), "10");
        m_view->jump(10); // the running time does not disturb
        QCOMPARE(field->text(), "10");
        QTest::keyClick(field, Qt::Key_Escape);
        QCOMPARE(field->text(), "08:10:10");
        QVERIFY(m_view->hasFocus());
        QCOMPARE(activated.count(), 0); // Enter was meant for the field
    }

    void playsFaster()
    {
        createView();
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing"});
        m_rtsp->silent = false;
        m_rtsp->password = m_web->password;
        m_rtsp->plays = true;
        m_view->setActive(true);
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QTRY_VERIFY(player().isPlaying());
        emit m_view->findChild<Timeline *>()->timeChosen(at("2026-12-28T08:10:00Z"));
        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        QTRY_COMPARE_WITH_TIMEOUT(m_view->view()->player().state(), State::Playing, 10'000);
        QCOMPARE(m_rtsp->speeds.last(), "4.000");
        const auto speed = [&] {
            QTest::qWait(300);
            [&] { QTRY_COMPARE_WITH_TIMEOUT(m_view->view()->player().state(), State::Playing, 10'000); }();
            QTest::qWait(1000); // at first the time catches up
            const QDateTime from = player().position();
            QElapsedTimer timer;
            timer.start();
            QTest::qWait(3000);
            return double(from.msecsTo(player().position())) / double(timer.elapsed());
        };
        const double four = speed();
        QVERIFY2(four > 3.5 && four < 4.5, qPrintable(QString::number(four)));
        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        const double eight = speed();
        QVERIFY2(eight > 7 && eight < 9, qPrintable(QString::number(eight)));
        for (int i = 0; i < 3; ++i)
            QTest::keyClick(m_view.get(), Qt::Key_Minus);
        const double one = speed();
        QVERIFY2(one > 0.8 && one < 1.2, qPrintable(QString::number(one)));
        QCOMPARE(m_view->view()->player().state(), State::Playing);
        QCOMPARE(m_rtsp->speeds.last(), "8.000"); // nothing special for normal speed
        QCOMPARE(m_rtsp->badLogins, 0);

        // Pictures of this camera, twice in the same second, and one of a camera without a stream
        QTemporaryDir folder;
        LiveView empty;
        const Camera camera{m_device, 2, "Hof/Tor"};
        const QDateTime time = at("2026-12-28T08:10:00Z");
        const auto [files, failed] = screenshots(
            {{m_view->view(), camera, time}, {m_view->view(), camera, time}, {&empty, camera, time}},
            folder.path());
        QCOMPARE(failed, 1);
        QCOMPARE(QDir(folder.path()).entryList(QDir::Files),
                 QStringList({"Hof_Tor 2026-12-28T08-10-00 (2).png", "Hof_Tor 2026-12-28T08-10-00.png"}));
        for (const QString &file : files)
        {
            const QImage image(file); // a square one, so there were black bars beside it
            QVERIFY(image.width() > 100 && qAbs(image.width() - image.height()) <= 2);
            const QColor middle = image.pixelColor(image.rect().center());
            QVERIFY(middle.red() > 10 && qAbs(middle.red() - middle.green()) < 5); // grey, not green
        }
    }

    void zoomShowsAPart()
    {
        createView();
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing"});
        m_rtsp->silent = false;
        m_rtsp->password = m_web->password;
        m_rtsp->plays = true;
        m_view->setActive(true);
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        LiveView *view = m_view->view();
        QTRY_COMPARE_WITH_TIMEOUT(view->player().state(), State::Playing, 10'000);
        // How much lighter the right and the bottom of the view are than its top left.
        const auto differences = [&] {
            const QImage image = LiveView::pictures({view}).value(0);
            const auto grey = [&](double x, double y) {
                return qGray(image.pixel(int(image.width() * x), int(image.height() * y)));
            };
            const int first = grey(0.1, 0.1);
            const auto rounded = [&](int value) { return qRound((value - first) / 18.6); }; // 16 on the screen
            return QPoint(rounded(grey(0.9, 0.1)), rounded(grey(0.1, 0.9)));
        };
        QTRY_COMPARE(differences(), QPoint(1, 2));
        view->setZoom({8, {0.5, 0.25}});
        QTRY_COMPARE(differences(), QPoint(1, 0));
        view->setZoom({8, {0.75, 0.5}});
        QTRY_COMPARE(differences(), QPoint(0, 2));

        // The next connection and the picture that is held while paused show the same part.
        QTest::keyClick(m_view.get(), Qt::Key_Left);
        QTRY_VERIFY(view->player().state() != State::Playing);
        QCOMPARE(differences(), QPoint(0, 2));
        QTRY_COMPARE_WITH_TIMEOUT(view->player().state(), State::Playing, 10'000);
        QTRY_COMPARE(differences(), QPoint(0, 2));
        QTest::keyClick(m_view.get(), Qt::Key_Space);
        QCOMPARE(view->player().state(), State::Idle);
        QCOMPARE(differences(), QPoint(0, 2));

        // Keys belong to the zoom only together with Alt.
        QTest::keyClick(m_view.get(), Qt::Key_Minus, Qt::AltModifier);
        QCOMPARE(view->zoom().factor, 6.4);
        QCOMPARE(player().rate(), 1.0);
        QTest::keyClick(m_view.get(), Qt::Key_0, Qt::AltModifier);
        QVERIFY(!view->isZoomed());
        QCOMPARE(view->zoom().center, QPointF(0.5, 0.5));

        // The place under the mouse stays where it is. Dragging moves the picture along.
        const auto wheel = [&](const QPoint &at, int angle) {
            QWheelEvent event(at, view->mapToGlobal(at), {}, {0, angle}, Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(view, &event);
        };
        for (int i = 0; i < 20; ++i)
            wheel(view->rect().center() - QPoint(view->height() / 4, view->height() / 4), 120);
        QCOMPARE(view->zoom().factor, LiveView::maxZoom);
        QVERIFY(qAbs(view->zoom().center.y() - 0.28125) < 0.005);
        QVERIFY(view->zoom().center.x() < 0.45); // less exact, because of the bars beside it
        const QPoint middle = view->rect().center();
        QTest::mousePress(view, Qt::LeftButton, {}, middle);
        QMouseEvent move(QEvent::MouseMove, middle + QPoint(0, view->height()),
                         view->mapToGlobal(middle + QPoint(0, view->height())), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view, &move);
        QTest::mouseRelease(view, Qt::LeftButton, {}, middle);
        QVERIFY(qAbs(view->zoom().center.y() - 0.15625) < 0.005);
        for (int i = 0; i < 20; ++i)
            wheel({5, 5}, -120);
        QVERIFY(!view->isZoomed());

        // Another camera starts with the whole picture.
        view->setZoom({4, {0.5, 0.5}});
        m_view->setCamera(camera(3));
        QVERIFY(!view->isZoomed());
    }

    void playsSlowly_data()
    {
        QTest::addColumn<bool>("obeys");
        QTest::newRow("recorder is slow as well") << true;
        QTest::newRow("recorder ignores it") << false;
    }
    void playsSlowly()
    {
        QFETCH(bool, obeys);
        startStream();
        m_rtsp->onlyNormalSpeed = !obeys;
        QTest::keyClick(m_view.get(), Qt::Key_Minus);
        QCOMPARE(player().rate(), 0.5);
        QTRY_VERIFY(m_rtsp->speeds.contains("0.500"));
        QTRY_COMPARE_WITH_TIMEOUT(m_view->view()->player().state(), State::Playing, 10'000);
        QTest::qWait(1000);
        const QDateTime from = player().position();
        const int grey = middle();
        QElapsedTimer timer;
        timer.start();
        QTest::qWait(3000);
        const double speed = double(from.msecsTo(player().position())) / double(timer.elapsed());
        QVERIFY2(speed > 0.4 && speed < 0.6, qPrintable(QString::number(speed)));
        // The pictures are as slow as the clock: one step of grey each, 25 in a second.
        const int pictures = int((middle() - grey + 186) % 186 / 1.164);
        QVERIFY2(qAbs(pictures - 37) < 10, qPrintable(QString::number(pictures)));
        QCOMPARE(player().rate(), 0.5); // not refused
        QCOMPARE(m_view->view()->player().state(), State::Playing);
    }

    void stepsThroughSinglePictures()
    {
        startStream();
        LiveView *view = m_view->view();
        QTest::qWait(1500);
        QTest::keyClick(m_view.get(), Qt::Key_Space);
        const int held = middle();
        const QDateTime time = player().position();
        QTest::keyClick(m_view.get(), Qt::Key_Period);
        QTRY_COMPARE_WITH_TIMEOUT(view->heldPicture().size(), QSize(32, 32), 10'000);
        const int first = middle();
        QVERIFY2(first - held >= 0 && first - held <= 3, qPrintable(QString("%1 %2").arg(held).arg(first)));
        QCOMPARE(time.msecsTo(player().position()), 40);
        QCOMPARE(view->player().state(), State::Idle);

        // From now on every step is exact, and at once.
        const auto grey = [](int number) { return qRound((40 + number % 160 - 16) * 1.1644); };
        int number = 0;
        while (grey(number) != first && number < 160)
            ++number;
        QVERIFY(number < 160);
        const auto step = [&](int direction) {
            QTest::keyClick(m_view.get(), direction > 0 ? Qt::Key_Period : Qt::Key_Comma);
            number += direction;
        };
        for (const int direction : {1, 1, 1, -1, -1, -1, -1, -1}) {
            step(direction);
            QVERIFY(qAbs(middle() - grey(number)) <= 1);
        }
        QCOMPARE(time.msecsTo(player().position()), -40);
        // Beyond what is in memory more is read, in both directions.
        const auto far = [&](int direction, int count) {
            for (int i = 0; i < count; ++i) {
                const QDateTime before = player().position();
                step(direction);
                [&] { QTRY_VERIFY_WITH_TIMEOUT(player().position() != before, 10'000); }();
                if (qAbs(middle() - grey((number + 1600) % 160)) > 1)
                    return false;
            }
            return true;
        };
        QVERIFY(far(-1, 60));
        QVERIFY(far(+1, 150));
        QCOMPARE(m_rtsp->badLogins, 0);

        // A screenshot has the full resolution now. Playing goes on from here.
        QCOMPARE(LiveView::pictures({view}).first().size(), QSize(32, 32));
        const QDateTime here = player().position();
        QTest::keyClick(m_view.get(), Qt::Key_Space);
        QCOMPARE(player().position(), here);
        QTRY_COMPARE_WITH_TIMEOUT(view->player().state(), State::Playing, 10'000);
    }

    void liveScreenshotAsksTheCamera()
    {
        QTemporaryDir folder;
        LiveView view;
        const Screenshot::Picture picture{&view, camera(2), at("2026-12-28T08:10:00Z"),
                                          GridView::Access{m_device, *m_login, {}}};
        const QString path = "/ISAPI/Streaming/channels/201/picture";
        m_web->documents[path] = "\xFF\xD8 picture";
        const auto [files, failed] = screenshots({picture}, folder.filePath("neu"));
        QCOMPARE(failed, 0);
        QCOMPARE(files, QStringList{folder.filePath("neu/K2 2026-12-28T08-10-00.jpg")});
        QCOMPARE(m_web->requests, QStringList{"GET " + path});

        // Something else than a picture: what is on the screen is taken, here nothing.
        m_web->documents[path] = "<html>";
        QCOMPARE(screenshots({picture}, folder.path()).second, 1);
        QVERIFY(QDir(folder.path()).entryList(QDir::Files).isEmpty());
    }

    void relayShortensTimes()
    {
        m_rtsp->silent = false;
        m_rtsp->open = true;
        SpeedRelay relay("127.0.0.1", m_rtsp->serverPort(), 4);
        QSignalSpy refused(&relay, &SpeedRelay::refused);
        QTcpSocket player;
        player.setProxy(QNetworkProxy::NoProxy);
        player.connectToHost(QHostAddress::LocalHost, relay.listen());
        QByteArray received;
        connect(&player, &QTcpSocket::readyRead, this, [&] { received += player.readAll(); });
        const auto ask = [&](const QByteArray &request) {
            received.clear();
            player.write(request + "\r\n\r\n");
        };
        ask("DESCRIBE rtsp://x/a RTSP/1.0\r\nCSeq: 1");
        QTRY_VERIFY(received.contains("trackID=video\r\n"));
        QVERIFY(!received.contains("audio"));
        const qsizetype body = received.indexOf("\r\n\r\n") + 4;
        QVERIFY(received.contains("Content-Length: " + QByteArray::number(received.size() - body) + "\r\n"));
        ask("SETUP rtsp://x/a/trackID=video RTSP/1.0\r\nCSeq: 2\r\n"
            "Transport: RTP/AVP/TCP;unicast;interleaved=0-1");
        QTRY_VERIFY(received.contains("CSeq: 2"));
        ask("PLAY rtsp://x/a RTSP/1.0\r\nCSeq: 3\r\nRange: npt=0.000-");
        QTest::qWait(4000); // longer than it takes to judge the speed
        QCOMPARE(m_rtsp->speeds, QByteArrayList{"4.000"});
        QCOMPARE(m_rtsp->methods.count("PLAY"), 2);
        QCOMPARE(received.count("RTSP/1.0"), 1); // the player knows nothing of the second one
        QCOMPARE(refused.count(), 0);
        QList<quint32> times;
        for (qsizetype i = received.indexOf(char(36)); i >= 0 && i + 16 <= received.size();
             i += 4 + qFromBigEndian<quint16>(received.constData() + i + 2)) {
            QCOMPARE(received.at(i), char(36));
            const auto time = qFromBigEndian<quint32>(received.constData() + i + 8);
            if (times.isEmpty() || times.last() != time)
                times << time;
        }
        QVERIFY(times.size() > 200);
        for (qsizetype i = 1; i < times.size(); ++i)
            QCOMPARE(times.at(i) - times.at(i - 1), 900u); // a quarter of 3600
    }

    void refusedSpeedGoesOnAtNormalSpeed()
    {
        createView();
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing"});
        m_rtsp->silent = false;
        m_rtsp->password = m_web->password;
        m_rtsp->plays = m_rtsp->onlyNormalSpeed = true;
        m_view->setActive(true);
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QTRY_VERIFY(player().isPlaying());
        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        QCOMPARE(player().rate(), 2.0);
        QTRY_COMPARE_WITH_TIMEOUT(player().rate(), 1.0, 10'000);
        QVERIFY(player().isPlaying());
        QTRY_COMPARE_WITH_TIMEOUT(m_view->view()->player().state(), State::Playing, 10'000);
        QCOMPARE(m_rtsp->speeds, QByteArrayList{"2.000"});
    }

    void wrongLoginIsTriedOnceWhenFast()
    {
        createView();
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing"});
        m_rtsp->silent = false;
        m_rtsp->password = m_web->password;
        m_rtsp->plays = true;
        m_view->setActive(true);
        QSignalSpy rejected(m_view.get(), &PlaybackView::loginRejected);
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QTRY_COMPARE_WITH_TIMEOUT(m_view->view()->player().state(), State::Playing, 10'000);
        m_login->password = "falsch";
        QTest::keyClick(m_view.get(), Qt::Key_Plus);
        QTRY_COMPARE_WITH_TIMEOUT(rejected.count(), 1, 10'000);
        QTest::qWait(1000);
        QCOMPARE(m_rtsp->badLogins, 1);
        QVERIFY(!player().isPlaying());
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
    std::pair<QStringList, int> screenshots(const QList<Screenshot::Picture> &pictures,
                                            const QString &folder)
    {
        auto *screenshot = new Screenshot(pictures, folder, this);
        QSignalSpy finished(screenshot, &Screenshot::finished);
        screenshot->start();
        [&] { QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10'000); }();
        return {finished.value(0).value(0).toStringList(), finished.value(0).value(1).toInt()};
    }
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
    // Plays from 08:10 on.
    void startStream()
    {
        createView();
        m_web->documents[m_path] =
            FakeDevice::found({"2026-12-28T08:00:00Z 2026-12-28T09:00:00Z timing"});
        m_rtsp->silent = false;
        m_rtsp->password = m_web->password;
        m_rtsp->plays = true;
        m_view->setActive(true);
        m_view->setCamera(Camera{m_device, 2, "Hof"});
        QTRY_VERIFY(player().isPlaying());
        emit m_view->findChild<Timeline *>()->timeChosen(at("2026-12-28T08:10:00Z"));
        QTRY_COMPARE_WITH_TIMEOUT(m_view->view()->player().state(), State::Playing, 10'000);
    }
    // Grey of the first quarter of the picture
    int middle() const
    {
        const QImage image = LiveView::pictures({m_view->view()}).value(0);
        return image.isNull() ? -1 : qGray(image.pixel(image.width() / 5, image.height() / 5));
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
