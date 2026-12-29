#pragma once

#include <QCryptographicHash>
#include <QHash>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>

// Web server of a simulated Hikvision device with digest login.
class FakeDevice : public QTcpServer
{
public:
    FakeDevice()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    static QByteArray info(const QByteArray &serial = "DS-TEST20200101AAWR123456789")
    {
        return "<?xml version=\"1.0\"?><DeviceInfo version=\"2.0\" xmlns=\"http://x/ver20\">"
               "<deviceName>Hof &amp; Garten</deviceName><model>DS-TEST</model><serialNumber>"
            + serial + "</serialNumber></DeviceInfo>";
    }

    QHash<QString, QByteArray> documents; // everything else is answered with 404
    QHash<QString, QByteArray> statuses;  // e.g. "403 Forbidden", also after a correct login
    QByteArray rejection;                 // body sent with 401
    QString user = QStringLiteral("viewer");
    QString password = QStringLiteral("p@ ss:\"1");
    QStringList requests; // "GET /path", without those that only fetched the challenge
    int badLogins = 0;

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

    static QString field(const QString &text, const QString &name)
    {
        return QRegularExpression(QStringLiteral("\\b%1=\"?([^\",\r]*)").arg(name))
            .match(text).captured(1);
    }

    void answer(QTcpSocket *socket, const QString &request)
    {
        const QString method = request.section(u' ', 0, 0);
        const QString path = request.section(u' ', 1, 1);
        QByteArray status = "401 Unauthorized\r\nWWW-Authenticate: Digest realm=\"cam\", "
                            "qop=\"auth\", nonce=\"abc\"";
        QByteArray body = rejection;
        if (request.contains("Authorization: Digest", Qt::CaseInsensitive)) {
            const auto md5 = [](const QString &s) {
                return QString::fromLatin1(
                    QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Md5).toHex());
            };
            const QString expected =
                md5(md5(user + ":cam:" + password) + ":abc:" + field(request, "nc") + u':'
                    + field(request, "cnonce") + ":auth:" + md5(method + u':' + path));
            if (field(request, "response") == expected) {
                requests << method + u' ' + path;
                body = documents.value(path);
                status = statuses.value(path, body.isEmpty() ? "404 Not Found" : "200 OK");
            } else {
                ++badLogins;
            }
        }
        socket->write("HTTP/1.1 " + status + "\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    }

    QHash<QTcpSocket *, QByteArray> m_buffers;
};
