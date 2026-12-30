#include "player/VlcPlayer.h"

#include "player/VlcSession.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QNetworkProxy>
#include <QTcpSocket>
#include <QThread>
#include <QWidget>

#include <algorithm>

using namespace std::chrono_literals;

VlcPlayer::VlcPlayer(QWidget *host)
    : m_host(host), m_socket(new QTcpSocket(this))
{
    m_socket->setProxy(QNetworkProxy::NoProxy);
    connect(m_socket, &QTcpSocket::connected, this, &VlcPlayer::startSession);
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
        if (!m_reachTimer.isActive())
            return;
        switch (e) {
        case QAbstractSocket::HostNotFoundError: fail(Error::HostNotFound); break;
        case QAbstractSocket::ConnectionRefusedError: fail(Error::Refused); break;
        default: fail(Error::Unreachable); break;
        }
    });

    m_reachTimer.setSingleShot(true);
    connect(&m_reachTimer, &QTimer::timeout, this, [this] { fail(Error::Unreachable); });
    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, &VlcPlayer::checkReachable);
    m_superviseTimer.setInterval(200ms);
    connect(&m_superviseTimer, &QTimer::timeout, this, &VlcPlayer::supervise);
}

VlcPlayer::~VlcPlayer()
{
    dropConnection();
    QElapsedTimer waited;
    waited.start();
    while (m_openSessions > 0 && waited.durationElapsed() < 5s) {
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(5);
    }
}

void VlcPlayer::open(const StreamSource &source)
{
    m_source = source;
    reconnect();
}

void VlcPlayer::close()
{
    dropConnection();
    m_source = {};
    setState(State::Idle, Error::None);
}

void VlcPlayer::reconnect()
{
    if (m_source.url.isEmpty())
        return;
    dropConnection();
    m_failures = 0;
    setState(State::Connecting, Error::None);
    checkReachable();
}

void VlcPlayer::setMuted(bool muted)
{
    m_muted = muted;
    if (m_session)
        m_session->setMuted(muted);
}

void VlcPlayer::setSection(const QRectF &section)
{
    m_section = section;
    if (m_session)
        m_session->setSection(section);
}

QSizeF VlcPlayer::pictureSize() const { return m_session ? m_session->pictureSize() : QSizeF(); }

qint64 VlcPlayer::streamTime() const { return m_session ? m_session->streamTime() : -1; }

std::chrono::milliseconds VlcPlayer::retryDelay(const Timing &timing, int failures)
{
    const int doublings = std::clamp(failures - 1, 0, 10);
    return std::min(timing.firstRetry * (1 << doublings), timing.maxRetry);
}

// A plain TCP connection first. libVLC reports every failure alike, while the socket tells
// a wrong address from a closed port.
void VlcPlayer::checkReachable()
{
    m_reachTimer.start(m_timing.reach);
    m_socket->connectToHost(m_source.url.host(), quint16(m_source.url.port(554)));
}

void VlcPlayer::startSession()
{
    m_reachTimer.stop();
    m_socket->abort();

    auto *session = new VlcSession(m_source, m_muted, m_host);
    m_session = session;
    ++m_openSessions;
    connect(session, &QObject::destroyed, this, [this] { --m_openSessions; });
    connect(session, &VlcSession::loginRequested, this, [this] { fail(Error::LoginRejected); });
    connect(session, &VlcSession::speedRefused, this, &VlcPlayer::speedRefused);
    const auto onStopped = [this] {
        fail(m_state == State::Playing ? Error::StreamLost : Error::StreamRejected);
    };
    connect(session, &VlcSession::failed, this, onStopped);
    connect(session, &VlcSession::ended, this, onStopped);

    if (!session->start()) {
        fail(Error::EngineFailed);
        return;
    }
    m_lastPictures = 0;
    m_sinceProgress.start();
    m_superviseTimer.start();
}

// libVLC does not report streams that silently stop delivering, so watch the decoder.
void VlcPlayer::supervise()
{
    const int pictures = m_session ? m_session->decodedPictures() : 0;
    if (pictures != m_lastPictures) {
        m_lastPictures = pictures;
        m_sinceProgress.start();
        if (m_state != State::Playing) {
            m_session->setSection(m_section);
            m_session->showVideo();
            m_sincePlaying.start();
            setState(State::Playing, Error::None);
        }
    }

    if (m_state == State::Playing) {
        if (m_sinceProgress.durationElapsed() > m_timing.frozen)
            fail(Error::PictureFrozen);
        else if (m_sincePlaying.durationElapsed() > m_timing.stable)
            m_failures = 0;
    } else if (m_sinceProgress.durationElapsed() > m_timing.firstPicture) {
        fail(m_session && m_session->isOpened() ? Error::NoPicture : Error::StreamRejected);
    }
}

void VlcPlayer::fail(Error error)
{
    dropConnection();
    if (error == Error::LoginRejected || error == Error::EngineFailed) {
        setState(State::Failed, error);
        return;
    }
    ++m_failures;
    m_retryTimer.start(retryDelay(m_timing, m_failures));
    setState(State::Reconnecting, error);
}

void VlcPlayer::dropConnection()
{
    m_reachTimer.stop();
    m_retryTimer.stop();
    m_superviseTimer.stop();
    m_socket->abort();
    if (m_session) {
        m_session->retire();
        m_session.clear();
    }
}

void VlcPlayer::setState(State state, Error error)
{
    if (m_state == state && m_error == error)
        return;
    m_state = state;
    m_error = error;
    emit stateChanged();
}
