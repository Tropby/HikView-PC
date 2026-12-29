#pragma once

#include "core/StreamSource.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>

class QTcpSocket;
class QWidget;
class VlcSession;

// Plays one live stream inside a host widget and keeps it running.
//
// Connection problems are retried with growing delays. Rejected credentials are not:
// repeated attempts would lock the account on the device.
class VlcPlayer : public QObject
{
    Q_OBJECT

public:
    enum class State { Idle, Connecting, Playing, Reconnecting, Failed };
    Q_ENUM(State)

    enum class Error {
        None,
        EngineFailed,    // libVLC could not be started
        HostNotFound,    // name could not be resolved
        Refused,         // device answers, but nothing listens on the RTSP port
        Unreachable,     // no answer at all
        LoginRejected,
        StreamRejected,  // connected, but the device does not deliver this stream
        NoPicture,       // stream runs, but nothing can be decoded
        StreamLost,
        PictureFrozen,
    };
    Q_ENUM(Error)

    struct Timing
    {
        std::chrono::milliseconds reach{5'000};
        std::chrono::milliseconds firstPicture{15'000};
        std::chrono::milliseconds frozen{5'000};
        std::chrono::milliseconds stable{30'000};
        std::chrono::milliseconds firstRetry{2'000};
        std::chrono::milliseconds maxRetry{30'000};
    };

    explicit VlcPlayer(QWidget *host);
    // Waits a few seconds at most for running sessions, processing events meanwhile.
    ~VlcPlayer() override;

    void open(const StreamSource &source);
    void close();
    void reconnect();
    // Used from the next attempt on; the running stream goes on.
    void setNextSource(const StreamSource &source) { m_source = source; }
    // Speed of a recording. Whether the device goes along shows in streamTime().
    void setRate(double rate);
    qint64 streamTime() const; // ms, from an unknown starting point; -1: unknown
    void setMuted(bool muted);

    State state() const { return m_state; }
    Error error() const { return m_error; }
    bool isMuted() const { return m_muted; }

    void setTiming(const Timing &timing) { m_timing = timing; }
    static std::chrono::milliseconds retryDelay(const Timing &timing, int failures);

signals:
    void stateChanged();

private:
    void checkReachable();
    void startSession();
    void supervise();
    void fail(Error error);
    void dropConnection();
    void setState(State state, Error error);

    QWidget *m_host;
    Timing m_timing;
    StreamSource m_source;
    State m_state = State::Idle;
    Error m_error = Error::None;
    bool m_muted = true;
    double m_rate = 1;
    int m_failures = 0;
    int m_openSessions = 0;

    QTcpSocket *m_socket;
    QPointer<VlcSession> m_session;
    QTimer m_reachTimer;
    QTimer m_retryTimer;
    QTimer m_superviseTimer;
    int m_lastPictures = 0;
    QElapsedTimer m_sinceProgress;
    QElapsedTimer m_sincePlaying;
};
