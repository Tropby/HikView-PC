#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTcpServer>
#include <QTimer>

#include <deque>
#include <optional>

class QTcpSocket;

// Stands between libVLC and a recorder in order to play a recording faster or slower.
//
// libVLC never asks a recorder of this manufacturer for another speed, because it neither
// understands how they state the length nor gets the speed confirmed. So the relay asks: once
// playing has begun, it sends a second PLAY with the wanted speed. It also moves the times in the
// stream closer together. What libVLC gets is an ordinary stream with more pictures per second.
//
// Slow motion works the same way, but does not depend on the recorder: what arrives too early
// waits here.
//
// Everything else is passed on as it is, including the login. There is no sound.
class SpeedRelay : public QObject
{
    Q_OBJECT

public:
    SpeedRelay(const QString &host, quint16 port, double speed, QObject *parent = nullptr);

    // Accepts a single connection, from this computer only. 0: that is not possible.
    quint16 listen();
    // Of the recording, by its times. libVLC only guesses it if the camera does not state it.
    // 0: not known yet.
    double frameRate() const;

signals:
    void refused(); // the recorder goes on at normal speed

private:
    void accept();
    void fromPlayer();
    void fromRecorder();
    void answer(QByteArray head, QByteArray body);
    void askForSpeed();
    bool passOn(char *packet, qsizetype size); // false: not wanted
    void judge();
    void queue(const char *packet, qsizetype size);
    void sendDue();
    void recorderGone();

    QString m_host;
    quint16 m_port;
    double m_speed;
    QTcpServer m_server;
    QTcpSocket *m_player = nullptr;
    QTcpSocket *m_recorder = nullptr;
    QByteArray m_requests; // not yet complete
    QByteArray m_answers;
    QByteArray m_play;     // the player's request
    int m_playNumber = -1;
    int m_ownNumber = -1;  // of the request that asks for the speed
    int m_videoChannel = 0;

    // Times in the stream, in 1/90000 seconds
    std::optional<quint32> m_firstTime;
    quint32 m_lastTime = 0;
    qint64 m_played = 0;
    int m_pictures = 0; // after the first one
    qint64 m_playedBefore = 0; // until the recorder agreed
    QElapsedTimer m_sinceAgreed;
    bool m_agreed = false;
    bool m_judged = false;

    // Slow motion: packets that are not due yet
    struct Waiting
    {
        qint64 due; // ms since the first one
        QByteArray packet;
    };
    std::deque<Waiting> m_waiting;
    qsizetype m_waitingBytes = 0;
    QElapsedTimer m_sinceFirst;
    QTimer m_sendTimer;
    bool m_ending = false;
};
