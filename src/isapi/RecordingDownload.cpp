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
                                     const QList<Recording> &recordings, const QString &file,
                                     QObject *parent)
    : QObject(parent), m_device(device), m_credentials(credentials), m_channel(channel)
    , m_from(from), m_to(to), m_file(file)
{
    for (const Recording &recording : recordings) {
        if (recording.end <= from || recording.start >= to)
            continue;
        if (m_example.isEmpty())
            m_example = recording.uri;
        const auto onDisk = Recordings::fileOf(recording.uri);
        if (onDisk && onDisk->named && !m_files.contains(recording.uri))
            m_files << recording.uri;
    }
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
    const QString uri = m_current >= 0
        ? m_files.at(m_current)
        : Recordings::address(m_device, m_channel, m_from.addMSecs(m_before.count()), m_to, m_example);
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

// The device does not send periods, so it is asked for whole files.
void RecordingDownload::periodRefused()
{
    if (m_current >= 0 || m_files.isEmpty())
        return finish(Error::NotOffered);
    dropReply();
    m_filter = {};
    if (!m_file.resize(0) || !m_file.seek(0))
        return finish(Error::CannotWrite);
    m_current = 0;
    requestFile();
}

void RecordingDownload::requestFile()
{
    const auto file = Recordings::fileOf(m_files.at(m_current));
    const QDateTime start = file->start;
    // Files may overlap if an alarm was recorded as well.
    const QDateTime from = m_current > 0 ? std::max(m_from, m_doneUntil) : m_from;
    if (file->end.isValid() && file->end <= from)
        return fileCompleted();
    m_doneUntil = std::max(from, file->end);
    m_filter.nextPiece(std::chrono::milliseconds(std::max<qint64>(0, start.msecsTo(from))),
                       std::chrono::milliseconds(start.msecsTo(m_to)));
    m_requests = 0;
    m_received = 0;
    request(m_current > 0 && m_post);
}

void RecordingDownload::fileCompleted()
{
    dropReply();
    if (++m_current < m_files.size())
        return requestFile();
    // There may be short gaps between the files.
    const auto missing = std::chrono::milliseconds(m_from.msecsTo(m_to)) - m_filter.covered();
    finish(m_filter.hasStarted() && missing <= 5s + 2s * m_files.size() ? Error::None
                                                                       : Error::NotOffered);
}

void RecordingDownload::receive()
{
    if (!m_reply || IsapiRequest::httpStatus(m_reply) != 200)
        return;
    const double before = progress();
    const QByteArray data = m_reply->readAll();
    m_received += data.size();
    const QByteArray filtered = m_filter.add(data);
    if (!m_filter.isUsable() || (!m_filter.hasPacks() && m_received > 64 * 1024)
        || isWholeFile(m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong())) {
        qCDebug(lcDownload) << "not usable:" << data.left(64).toHex(' ');
        return periodRefused();
    }
    if (m_file.write(filtered) != filtered.size())
        return finish(Error::CannotWrite);
    // The period was ignored; there is no telling where the wanted part is.
    if (m_current < 0
        && m_filter.covered() > std::chrono::milliseconds(m_from.msecsTo(m_to)) + 60s) {
        return periodRefused();
    }
    if (progress() != before)
        emit progressChanged();
    if (m_filter.isPastEnd())
        fileCompleted(); // the rest of the file is not needed
}

// Whether the device sends the whole file from its disk although only a part was asked for.
bool RecordingDownload::isWholeFile(qint64 bytes) const
{
    const auto file = Recordings::fileOf(m_example);
    return m_current < 0 && m_before == 0ms && file && file->bytes > 0 && qAbs(file->bytes - bytes) < 4096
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
        return periodRefused();
    }
    if (m_current >= 0)
        return intact ? fileCompleted() : finish(Error::NotOffered);
    if (isWholeFile(m_received))
        return periodRefused();
    m_filter.nextPiece();
    const auto covered = m_filter.covered() - m_before;
    m_before += covered;
    const auto missing = std::chrono::milliseconds(m_from.msecsTo(m_to)) - m_before;
    if (missing <= 5s)
        return finish(Error::None);
    // Some devices stop at the end of a file on their disk: go on from there.
    if (!intact || covered < 1s || m_requests > 200)
        return periodRefused();
    request(m_post);
}

void RecordingDownload::dropReply()
{
    if (QNetworkReply *reply = std::exchange(m_reply, nullptr)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void RecordingDownload::finish(Error error)
{
    dropReply();
    if (m_file.isOpen() && (!m_file.flush() && error == Error::None))
        error = Error::CannotWrite;
    m_file.close();
    emit finished(error);
}
