#include "player/SpeedRelay.h"

#include <QNetworkProxy>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr int ticks = 90'000; // per second, for all kinds of video
constexpr int lead = 300;      // ms. With more, libVLC hurries at the beginning.
constexpr qsizetype maxWaiting = 200'000'000;

QByteArray field(const QByteArray &head, const char *name)
{
    const QList<QByteArray> lines = head.split('\n');
    for (const QByteArray &line : lines) {
        const qsizetype colon = line.indexOf(':');
        if (colon > 0 && line.first(colon).trimmed().compare(name, Qt::CaseInsensitive) == 0)
            return line.sliced(colon + 1).trimmed();
    }
    return {};
}

void removeField(QByteArray &head, const char *name)
{
    QList<QByteArray> lines = head.split('\n');
    lines.removeIf([&](const QByteArray &line) {
        return line.first(std::max<qsizetype>(0, line.indexOf(':'))).trimmed()
                   .compare(name, Qt::CaseInsensitive) == 0;
    });
    head = lines.join('\n');
}

// Sound cannot simply be played at another speed.
QByteArray onlyVideo(const QByteArray &description)
{
    QByteArray result;
    bool wanted = true;
    for (const QByteArray &line : description.split('\n')) {
        if (line.startsWith("m="))
            wanted = line.startsWith("m=video");
        if (wanted && !line.trimmed().isEmpty())
            result += line.trimmed() + "\r\n";
    }
    return result;
}

} // namespace

SpeedRelay::SpeedRelay(const QString &host, quint16 port, double speed, QObject *parent)
    : QObject(parent), m_host(host), m_port(port), m_speed(speed)
{
    connect(&m_server, &QTcpServer::newConnection, this, &SpeedRelay::accept);
    m_sendTimer.setInterval(10);
    m_sendTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_sendTimer, &QTimer::timeout, this, &SpeedRelay::sendDue);
}

quint16 SpeedRelay::listen()
{
    m_server.setProxy(QNetworkProxy::NoProxy);
    return m_server.listen(QHostAddress::LocalHost) ? m_server.serverPort() : quint16(0);
}

void SpeedRelay::accept()
{
    if (m_player)
        return;
    m_player = m_server.nextPendingConnection();
    m_server.close();
    m_player->setParent(this);
    m_recorder = new QTcpSocket(this);
    m_recorder->setProxy(QNetworkProxy::NoProxy);
    connect(m_player, &QTcpSocket::readyRead, this, &SpeedRelay::fromPlayer);
    connect(m_recorder, &QTcpSocket::readyRead, this, &SpeedRelay::fromRecorder);
    connect(m_player, &QTcpSocket::disconnected, m_recorder, &QTcpSocket::disconnectFromHost);
    connect(m_player, &QTcpSocket::disconnected, &m_sendTimer, &QTimer::stop);
    connect(m_recorder, &QTcpSocket::disconnected, this, &SpeedRelay::recorderGone);
    connect(m_recorder, &QTcpSocket::errorOccurred, this, &SpeedRelay::recorderGone);
    m_recorder->connectToHost(m_host, m_port);
    m_recorder->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_player->setSocketOption(QAbstractSocket::LowDelayOption, 1);
}

void SpeedRelay::fromPlayer()
{
    m_requests += m_player->readAll();
    while (!m_requests.isEmpty()) {
        qsizetype size = 0;
        if (m_requests.startsWith('$')) { // report about what has been received
            if (m_requests.size() < 4)
                return;
            size = 4 + qFromBigEndian<quint16>(m_requests.constData() + 2);
        } else {
            const qsizetype end = m_requests.indexOf("\r\n\r\n");
            if (end < 0)
                return;
            const QByteArray head = m_requests.first(end);
            size = end + 4 + field(head, "Content-Length").toInt();
            if (head.startsWith("PLAY ")) {
                m_play = head;
                m_playNumber = field(head, "CSeq").toInt();
            }
        }
        if (m_requests.size() < size)
            return;
        m_recorder->write(m_requests.first(size));
        m_requests.remove(0, size);
    }
}

void SpeedRelay::fromRecorder()
{
    m_answers += m_recorder->readAll();
    char *data = m_answers.data();
    const qsizetype available = m_answers.size();
    qsizetype position = 0;
    while (position < available) {
        const char first = data[position];
        if (first == '$') {
            if (available - position < 4)
                break;
            const qsizetype size = 4 + qFromBigEndian<quint16>(data + position + 2);
            if (available - position < size)
                break;
            if (passOn(data + position, size)) {
                if (m_speed < 1)
                    queue(data + position, size);
                else
                    m_player->write(data + position, size);
            }
            position += size;
        } else if (first >= 'A' && first <= 'Z') {
            const qsizetype end = m_answers.indexOf("\r\n\r\n", position);
            if (end < 0)
                break;
            const QByteArray head = m_answers.sliced(position, end - position);
            const qsizetype length = std::max(0, field(head, "Content-Length").toInt());
            if (available - end - 4 < length)
                break;
            answer(head, m_answers.sliced(end + 4, length));
            data = m_answers.data();
            position = end + 4 + length;
        } else {
            ++position; // some devices leave remains between the packets
        }
    }
    m_answers.remove(0, position);
    judge();
}

void SpeedRelay::answer(QByteArray head, QByteArray body)
{
    const int number = field(head, "CSeq").toInt();
    const bool good = head.startsWith("RTSP/1.0 200");
    if (m_ownNumber >= 0 && number == m_ownNumber) {
        m_ownNumber = -1;
        if (good) {
            m_agreed = true;
            m_playedBefore = m_played;
            m_sinceAgreed.start();
        } else {
            m_judged = true;
            if (m_speed > 1)
                emit refused();
        }
        return;
    }
    static const QRegularExpression channel(QStringLiteral("interleaved=(\\d+)"));
    if (const auto match = channel.match(QString::fromLatin1(field(head, "Transport"))); match.hasMatch())
        m_videoChannel = match.captured(1).toInt(); // there is only one
    if (field(head, "Content-Type").startsWith("application/sdp")) {
        body = onlyVideo(body);
        removeField(head, "Content-Length");
        head = head.trimmed() + "\r\nContent-Length: " + QByteArray::number(body.size());
    }
    m_player->write(head + "\r\n\r\n" + body);
    if (good && number == m_playNumber) {
        m_playNumber = -1;
        askForSpeed();
    }
}

// The login of the first request is valid for this one too: same method, same address.
void SpeedRelay::askForSpeed()
{
    m_ownNumber = field(m_play, "CSeq").toInt() + 1;
    QByteArray request = m_play;
    for (const char *name : {"CSeq", "Range", "Scale"})
        removeField(request, name);
    m_recorder->write(request.trimmed() + "\r\nCSeq: " + QByteArray::number(m_ownNumber)
                      + "\r\nScale: " + QByteArray::number(m_speed, 'f', 3) + "\r\n\r\n");
}

double SpeedRelay::frameRate() const
{
    return m_played > 0 ? double(m_pictures) * ticks / double(m_played) : 0;
}

bool SpeedRelay::passOn(char *packet, qsizetype size)
{
    // The reports of the recorder contain the original times. They only serve to match the sound.
    if (quint8(packet[1]) != m_videoChannel || size < 4 + 12)
        return false;
    char *field = packet + 4 + 4;
    const quint32 time = qFromBigEndian<quint32>(field);
    if (!m_firstTime)
        m_firstTime = m_lastTime = time;
    m_played += qint32(time - m_lastTime);
    if (time != m_lastTime)
        ++m_pictures;
    m_lastTime = time;
    qToBigEndian(quint32(*m_firstTime + std::llround(double(m_played) / m_speed)), field);
    return true;
}

void SpeedRelay::queue(const char *packet, qsizetype size)
{
    if (!m_sinceFirst.isValid())
        m_sinceFirst.start();
    const double time = double(m_played) * 1000 / ticks / m_speed;
    m_waiting.push_back({qint64(time) - lead, QByteArray(packet, size)});
    m_waitingBytes += size;
    sendDue();
    if (!m_waiting.empty() && !m_sendTimer.isActive() && m_player->isOpen())
        m_sendTimer.start();
    // Only if the recorder ignores the speed, after some minutes. What is here is still played;
    // then the stream ends, and the player connects again where it is.
    if (m_waitingBytes > maxWaiting)
        m_recorder->disconnectFromHost();
}

void SpeedRelay::sendDue()
{
    while (!m_waiting.empty() && m_waiting.front().due <= m_sinceFirst.elapsed()) {
        m_player->write(m_waiting.front().packet);
        m_waitingBytes -= m_waiting.front().packet.size();
        m_waiting.pop_front();
    }
    if (!m_waiting.empty())
        return;
    m_sendTimer.stop();
    if (m_ending)
        m_player->disconnectFromHost();
}

void SpeedRelay::recorderGone()
{
    m_ending = true;
    if (m_waiting.empty())
        m_player->disconnectFromHost();
}

// Some recorders may agree and still not go faster.
void SpeedRelay::judge()
{
    if (m_speed < 1 || !m_agreed || m_judged || m_sinceAgreed.elapsed() < 3000)
        return;
    m_judged = true;
    const double played = double(m_played - m_playedBefore) / ticks;
    if (played < 1.3 * double(m_sinceAgreed.elapsed()) / 1000)
        emit refused();
}
