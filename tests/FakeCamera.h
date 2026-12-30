#pragma once

#include "FakeDevice.h"
#include "core/Device.h"

#include <QCryptographicHash>
#include <QHash>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QtEndian>

// Minimal RTSP server: demands a digest login. Once it is correct, it answers 404 or plays a
// recording the way recorders do: they change the speed without confirming it.
class FakeCamera : public QTcpServer
{
public:
    FakeCamera()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    StreamSource source(const QString &user, const QString &password) const
    {
        return Device{.host = "127.0.0.1", .rtspPort = serverPort()}.stream(1, false, {user, password});
    }

    QByteArrayList methods;
    int goodLogins = 0;
    int badLogins = 0;
    bool silent = false;
    bool plays = false;
    bool open = false; // no login
    bool onlyNormalSpeed = false;
    QByteArrayList speeds; // as asked for

private:
    void read(QTcpSocket *socket)
    {
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        qsizetype end;
        while ((end = buffer.indexOf("\r\n\r\n")) >= 0) {
            const QString request = QString::fromUtf8(buffer.left(end));
            buffer.remove(0, end + 4);
            answer(socket, request);
        }
    }

    static QString field(const QString &text, const QString &pattern)
    {
        return QRegularExpression(pattern, QRegularExpression::MultilineOption)
            .match(text).captured(1);
    }

    void answer(QTcpSocket *socket, const QString &request)
    {
        const QString method = request.section(u' ', 0, 0);
        methods << method.toLatin1();
        if (silent)
            return;

        QByteArray status = "200 OK\r\nPublic: OPTIONS, DESCRIBE, SETUP, PLAY, TEARDOWN";
        if (method != "OPTIONS") {
            status = "401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"cam\", nonce=\"abc\"";
            if (open) {
                status = play(socket, method, request);
            } else if (request.contains("Authorization: Digest")) {
                const auto md5 = [](const QString &s) {
                    return QString::fromLatin1(
                        QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Md5).toHex());
                };
                const QString expected =
                    md5(md5(QStringLiteral("viewer:cam:") + password) + ":abc:"
                        + md5(method + u':' + field(request, "uri=\"([^\"]*)\"")));
                if (field(request, "response=\"([^\"]*)\"") == expected) {
                    ++goodLogins;
                    status = plays ? play(socket, method, request) : QByteArray("404 Not Found");
                } else {
                    ++badLogins;
                }
            }
        }
        socket->write("RTSP/1.0 " + status + "\r\nCSeq: "
                      + field(request, "^CSeq: (\\d+)").toLatin1() + "\r\n"
                      + (status.contains("/sdp") ? description() : QByteArray("\r\n")));
    }

    static QByteArray description()
    {
        const QByteArray text = "v=0\r\no=- 1 0 IN IP4 0.0.0.0\r\ns=HIK Media Server\r\nt=0 0\r\n"
                                "a=control:*\r\na=range:clock=20261228T080000Z-20261228T090000Z\r\n"
                                "m=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\n"
                                "a=control:trackID=video\r\n"
                                "m=audio 0 RTP/AVP 0\r\na=control:trackID=audio\r\n";
        return "Content-Length: " + QByteArray::number(text.size()) + "\r\n\r\n" + text;
    }

    QByteArray play(QTcpSocket *socket, const QString &method, const QString &request)
    {
        if (method == "DESCRIBE")
            return "200 OK\r\nContent-Type: application/sdp";
        if (method == "SETUP")
            return "200 OK\r\nSession: 7;timeout=60\r\nTransport: "
                + field(request, "^Transport: ([^\r]*)").toLatin1();
        if (method == "PLAY") {
            const QByteArray scale = field(request, "^Scale: ([^\r]*)").toLatin1();
            if (!scale.isEmpty())
                speeds << scale;
            auto *timer = socket->findChild<QTimer *>();
            if (!timer) {
                // The same moment has the same picture, no matter where playing begins.
                const QTime start = QTime::fromString(field(request, "starttime=\\d+T(\\d{6})"), "HHmmss");
                if (start.isValid())
                    m_pictures[socket] = start.msecsSinceStartOfDay() / 40;
                timer = new QTimer(socket);
                timer->setTimerType(Qt::PreciseTimer);
                connect(timer, &QTimer::timeout, socket, [this, socket] { send(socket); });
            }
            timer->start(int(40 / (onlyNormalSpeed ? 1 : std::max(1.0, scale.toDouble()))));
        }
        return "200 OK\r\nSession: 7";
    }

    void send(QTcpSocket *socket)
    {
        int &number = m_pictures[socket];
        QByteArray rest = FakeDevice::picture(number).sliced(4);
        while (!rest.isEmpty()) {
            const qsizetype end = rest.indexOf(QByteArray("\0\0\0\1", 4));
            const QByteArray unit = end < 0 ? rest : rest.first(end);
            rest = end < 0 ? QByteArray() : rest.sliced(end + 4);
            QByteArray packet(16, '\0');
            packet[0] = '$';
            qToBigEndian(quint16(12 + unit.size()), packet.data() + 2);
            packet[4] = char(0x80);
            packet[5] = char(96 | (end < 0 ? 0x80 : 0));
            qToBigEndian(m_packets[socket]++, packet.data() + 6);
            qToBigEndian(quint32(4294900000u + quint32(number) * 3600u), packet.data() + 8); // overflows soon
            socket->write(packet + unit);
        }
        ++number;
    }

    QHash<QTcpSocket *, int> m_pictures;
    QHash<QTcpSocket *, quint16> m_packets;

    QHash<QTcpSocket *, QByteArray> m_buffers;

public:
    QString password = QStringLiteral("a b:c@d/ü\"#'x,");
};
