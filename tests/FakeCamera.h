#pragma once

#include "core/Device.h"

#include <QCryptographicHash>
#include <QHash>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>

// Minimal RTSP server: demands a digest login and answers 404 once it is correct.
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
            if (request.contains("Authorization: Digest")) {
                const auto md5 = [](const QString &s) {
                    return QString::fromLatin1(
                        QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Md5).toHex());
                };
                const QString expected =
                    md5(md5(QStringLiteral("viewer:cam:") + password) + ":abc:"
                        + md5(method + u':' + field(request, "uri=\"([^\"]*)\"")));
                if (field(request, "response=\"([^\"]*)\"") == expected) {
                    ++goodLogins;
                    status = "404 Not Found";
                } else {
                    ++badLogins;
                }
            }
        }
        socket->write("RTSP/1.0 " + status + "\r\nCSeq: "
                      + field(request, "^CSeq: (\\d+)").toLatin1() + "\r\n\r\n");
    }

    QHash<QTcpSocket *, QByteArray> m_buffers;

public:
    const QString password = QStringLiteral("a b:c@d/ü\"#'x,");
};
