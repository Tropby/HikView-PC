#pragma once

#include <QCryptographicHash>
#include <QHash>
#include <QPointer>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>

#include <optional>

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
    QByteArrayList contents; // what was sent along with requests
    QByteArrayList answers;  // for the next requests with contents, before the documents
    int badLogins = 0;
    bool postOnly = false;
    std::optional<QSslConfiguration> encryption; // speaks HTTPS then
    int connections = 0;
    QList<QPointer<QTcpSocket>> listeners; // to events; only accepted if there is a document for it

    static QByteArray alert(int channel, const QByteArray &type, bool active = true, const QByteArray &tag = "channelID")
    {
        const QByteArray xml = "<EventNotificationAlert version=\"2.0\" xmlns=\"http://x/ver20\"><" + tag + '>'
            + QByteArray::number(channel) + "</" + tag + "><eventType>" + type + "</eventType><eventState>"
            + (active ? "active" : "inactive") + "</eventState></EventNotificationAlert>";
        return "--boundary\r\nContent-Type: application/xml\r\nContent-Length: "
            + QByteArray::number(xml.size()) + "\r\n\r\n" + xml + "\r\n";
    }
    void sendToListeners(const QByteArray &data)
    {
        for (const auto &socket : listeners) {
            if (socket)
                socket->write(data);
        }
    }

    // Smallest possible H.264 picture: 32x32 pixels, not compressed. The four
    // quarters have greys of their own: 0, 16, 32 and 48 lighter than the first one.
    static QByteArray picture(int number)
    {
        QByteArray result;
        int bits = 0;
        const auto put = [&](quint32 value, int count) {
            while (count-- > 0) {
                if (bits++ % 8 == 0)
                    result += '\0';
                result.back() = char(result.back() | (value >> count & 1) << (7 - (bits - 1) % 8));
            }
        };
        const auto code = [&](quint32 value) { // Exp-Golomb
            int length = 0;
            while ((value + 1) >> (length + 1))
                ++length;
            put(0, length);
            put(value + 1, length + 1);
        };
        const auto unit = [&](quint32 type) {
            bits = 0;
            put(1, 32);
            put(type, 8);
        };
        const auto end = [&] {
            put(1, 1);
            put(0, (8 - bits % 8) % 8);
        };
        unit(0x67); // baseline profile, level 1, 2x2 blocks
        put(66, 8); put(0, 8); put(10, 8);
        for (const int value : {0, 0, 2, 0})
            code(value);
        put(0, 1); code(1); code(1); put(0b1100, 4);
        end();
        unit(0x68);
        code(0); code(0); put(0, 2);
        code(0); code(0); code(0);
        put(0, 3);
        code(0); code(0); code(0);
        put(0, 3);
        end();
        unit(0x65);
        code(0); code(7); code(0); put(0, 4); code(number % 2);
        put(0, 2); code(0);
        for (int block = 0; block < 4; ++block) {
            code(25);
            put(0, (8 - bits % 8) % 8);
            for (int i = 0; i < 384; ++i)
                put(i < 256 ? 40 + number % 160 + block * 16 : 128, 8);
        }
        end();
        return result;
    }

    // Recording as recorders keep it on their disks: G.711 sound of value 0x80, and pictures.
    static QByteArray programStream(int seconds, int clockStart = 5, bool pictures = false)
    {
        QByteArray result = "IMKH" + QByteArray(36, '1');
        const QByteArray map = pictures
            ? QByteArray("\0\0\1\xBC\0\x12\xE1\xFF\0\0\0\x08\x1B\xE0\0\0\x91\xC0\0\0\0\0\0\0", 24)
            : QByteArray("\0\0\1\xBC\0\x0E\xE1\xFF\0\0\0\4\x91\xC0\0\0\0\0\0\0", 20);
        for (int i = 0; i <= seconds * 25; ++i) {
            const qint64 t = clockStart * 90000 + i * 3600;
            const auto c = [](qint64 value) { return char(value); };
            result += QByteArray("\0\0\1\xBA", 4);
            for (const char byte : {c(0x44 | (t >> 28 & 3)), c(t >> 20), c((t >> 15 & 31) << 3 | 4 | (t >> 13 & 3)),
                                    c(t >> 5), c((t & 31) << 3 | 4), c(1), c(1), c(0x89), c(0xC3), c(0xF8)})
                result += byte;
            const QByteArray time{std::initializer_list<char>{c(0x21), c(t >> 22), c((t >> 15 & 127) << 1 | 1),
                                                              c(t >> 7), c((t & 127) << 1 | 1)}.begin(), 5};
            result += map;
            if (pictures) {
                const QByteArray data = picture(i);
                const qint64 size = data.size() + 8;
                result += QByteArray("\0\0\1\xE0", 4) + c(size >> 8) + c(size) + QByteArray("\x80\x80\5", 3)
                    + time + data;
            }
            result += QByteArray("\0\0\1\xC0\1\x48\x80\x80\5", 9) + time;
            result += QByteArray(320, char(0x80));
        }
        return result + QByteArray("\0\0\1\xB9", 4);
    }

    // Result of a search for recordings; each one is "start end kind".
    static QByteArray found(const QStringList &recordings, const QByteArray &status = "OK")
    {
        QByteArray xml = "<CMSearchResult version=\"2.0\"><responseStatus>true</responseStatus>"
                         "<responseStatusStrg>" + status + "</responseStatusStrg><matchList>";
        for (const QString &text : recordings) {
            const QByteArray start = text.section(u' ', 0, 0).toLatin1();
            const QByteArray end = text.section(u' ', 1, 1).toLatin1();
            xml += "<searchMatchItem><trackID>101</trackID><timeSpan><startTime>" + start
                + "</startTime><endTime>" + end + "</endTime></timeSpan><mediaSegmentDescriptor>"
                  "<contentType>video</contentType><playbackURI>rtsp://x/Streaming/tracks/101/"
                  "?starttime=20261228T000000Z&amp;endtime=20261228T010000Z&amp;name=a</playbackURI>"
                  "</mediaSegmentDescriptor><metadataMatches><metadataDescriptor>recordType.meta."
                  "hikvision.com/" + text.section(u' ', 2, 2).toLatin1()
                + "</metadataDescriptor></metadataMatches></searchMatchItem>";
        }
        return xml + "</matchList></CMSearchResult>";
    }

protected:
    void incomingConnection(qintptr handle) override
    {
        ++connections;
        auto *socket = encryption ? new QSslSocket(this) : new QTcpSocket(this);
        socket->setSocketDescriptor(handle);
        if (auto *encrypted = qobject_cast<QSslSocket *>(socket)) {
            encrypted->setSslConfiguration(*encryption);
            encrypted->startServerEncryption();
        }
        addPendingConnection(socket);
    }

private:
    void read(QTcpSocket *socket)
    {
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        qsizetype end;
        while ((end = buffer.indexOf("\r\n\r\n")) >= 0) {
            const QString request = QString::fromUtf8(buffer.left(end));
            static const QRegularExpression length(QStringLiteral("Content-Length: *(\\d+)"),
                                                   QRegularExpression::CaseInsensitiveOption);
            const qsizetype size = length.match(request).captured(1).toInt();
            if (buffer.size() < end + 4 + size)
                return;
            const QByteArray content = buffer.mid(end + 4, size);
            buffer.remove(0, end + 4 + size);
            answer(socket, request, content);
        }
    }

    static QString field(const QString &text, const QString &name)
    {
        return QRegularExpression(QStringLiteral("\\b%1=\"?([^\",\r]*)").arg(name))
            .match(text).captured(1);
    }

    void answer(QTcpSocket *socket, const QString &request, const QByteArray &content)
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
                if (!content.isEmpty()) {
                    contents << content;
                    if (!answers.isEmpty())
                        body = answers.takeFirst();
                }
                status = statuses.value(path, body.isEmpty() ? "404 Not Found" : "200 OK");
                if (postOnly && method != u"POST")
                    status = "405 Method Not Allowed";
            } else {
                ++badLogins;
            }
        }
        if (path == u"/ISAPI/Event/notification/alertStream" && status == "200 OK") {
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: multipart/mixed; boundary=boundary\r\n\r\n" + body);
            listeners << socket;
            return;
        }
        socket->write("HTTP/1.1 " + status + "\r\nContent-Length: "
                      + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    }

    QHash<QTcpSocket *, QByteArray> m_buffers;
};
