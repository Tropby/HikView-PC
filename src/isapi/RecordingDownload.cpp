#include "isapi/RecordingDownload.h"

#include "isapi/IsapiRequest.h"

#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <algorithm>
#include <utility>

using namespace std::chrono_literals;

// Shows what the device answers: set QT_LOGGING_RULES=hikview.download.debug=true
Q_LOGGING_CATEGORY(lcDownload, "hikview.download", QtInfoMsg)

RecordingDownload::RecordingDownload(const Device &device, const Credentials &credentials,
                                     int channel, const QDateTime &from, const QDateTime &to,
                                     const QString &example, const QString &file, QObject *parent)
    : QObject(parent), m_device(device), m_credentials(credentials), m_channel(channel)
    , m_from(from), m_to(to), m_example(example), m_file(file)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
}

RecordingDownload::~RecordingDownload()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
}

double RecordingDownload::progress() const
{
    const std::chrono::milliseconds wanted(m_from.msecsTo(m_to));
    return std::clamp(double(m_filter.covered().count()) / double(wanted.count()), 0.0, 1.0);
}

void RecordingDownload::start()
{
    if (!m_file.open(QIODevice::WriteOnly))
        return finish(Error::CannotWrite);
    request(false);
}

void RecordingDownload::request(bool post)
{
    m_post = post;
    ++m_requests;
    const QString uri = Recordings::address(m_device, m_channel, m_from.addMSecs(m_before.count()),
                                            m_to, m_example);
    const QByteArray terms = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<downloadRequest version=\"1.0\" xmlns=\"http://www.isapi.org/ver20/XMLSchema\">\n"
        "<playbackURI>" + uri.toHtmlEscaped().toUtf8() + "</playbackURI>\n"
        "</downloadRequest>\n";
    qCDebug(lcDownload).noquote() << (post ? "POST" : "GET") << uri;
    m_reply = IsapiRequest::downloadRecording(m_network, m_device, m_credentials, terms, post);
    m_reply->setReadBufferSize(8 * 1024 * 1024);
    connect(m_reply, &QNetworkReply::readyRead, this, &RecordingDownload::receive);
    connect(m_reply, &QNetworkReply::finished, this, &RecordingDownload::completed);
}

void RecordingDownload::receive()
{
    if (!m_reply || IsapiRequest::httpStatus(m_reply) != 200)
        return;
    const double before = progress();
    const QByteArray data = m_reply->readAll();
    m_received += data.size();
    const QByteArray filtered = m_filter.add(data);
    if (!m_filter.isUsable() || (!m_filter.hasStarted() && m_received > 64 * 1024)
        || isWholeFile(m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong())) {
        qCDebug(lcDownload) << "not usable:" << data.left(64).toHex(' ');
        return finish(Error::NotOffered);
    }
    if (m_file.write(filtered) != filtered.size())
        return finish(Error::CannotWrite);
    // The period was ignored; there is no telling where the wanted part is.
    if (m_filter.covered() > std::chrono::milliseconds(m_from.msecsTo(m_to)) + 60s)
        return finish(Error::NotOffered);
    if (progress() != before)
        emit progressChanged();
}

// Whether the device sends the whole file from its disk although only a part was asked for.
bool RecordingDownload::isWholeFile(qint64 bytes) const
{
    const auto file = Recordings::fileOf(m_example);
    return m_before == 0ms && file && file->bytes > 0 && qAbs(file->bytes - bytes) < 4096
        && qAbs(file->start.secsTo(m_from)) > 5;
}

void RecordingDownload::completed()
{
    receive();
    if (!m_reply)
        return;
    const int status = IsapiRequest::httpStatus(m_reply);
    const bool intact = m_reply->error() == QNetworkReply::NoError;
    qCDebug(lcDownload) << "status" << status << m_reply->errorString() << "covered"
                        << m_filter.covered() << (status == 200 ? QByteArray() : m_reply->readAll());
    std::exchange(m_reply, nullptr)->deleteLater();
    if (status == 401)
        return finish(Error::LoginRejected);
    if (status != 200) {
        // The documents of the manufacturer name both ways; every device knows only one.
        if (status != 0 && !m_post && m_requests == 1)
            return request(true);
        return finish(Error::NotOffered);
    }
    if (isWholeFile(m_received))
        return finish(Error::NotOffered);
    m_filter.endOfPiece();
    const auto covered = m_filter.covered() - m_before;
    m_before += covered;
    const auto missing = std::chrono::milliseconds(m_from.msecsTo(m_to)) - m_before;
    if (missing <= 5s)
        return finish(Error::None);
    // Some devices stop at the end of a file on their disk: go on from there.
    if (!intact || covered < 1s || m_requests > 200)
        return finish(Error::NotOffered);
    request(m_post);
}

void RecordingDownload::finish(Error error)
{
    if (m_reply) {
        QNetworkReply *reply = std::exchange(m_reply, nullptr);
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    if (m_file.isOpen() && (!m_file.flush() && error == Error::None))
        error = Error::CannotWrite;
    m_file.close();
    emit finished(error);
}
