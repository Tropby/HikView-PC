#include "isapi/RecordingSearch.h"

#include "isapi/IsapiMessages.h"
#include "isapi/IsapiRequest.h"

#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>

// Shows the raw answers: set QT_LOGGING_RULES=hikview.recordings.debug=true
Q_LOGGING_CATEGORY(lcRecordings, "hikview.recordings", QtInfoMsg)

RecordingSearch::RecordingSearch(const Device &device, const Credentials &credentials, int channel,
                                 const QDateTime &from, const QDateTime &to, QObject *parent)
    : QObject(parent), m_device(device), m_credentials(credentials), m_channel(channel)
    , m_from(from), m_to(to)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
}

void RecordingSearch::start() { request(m_from); }

void RecordingSearch::request(const QDateTime &from)
{
    m_position = from;
    ++m_pages;
    const QString terms = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<CMSearchDescription version=\"1.0\" xmlns=\"http://www.isapi.org/ver20/XMLSchema\">\n"
        "<searchID>%1</searchID>\n"
        "<trackIDList><trackID>%2</trackID></trackIDList>\n"
        "<timeSpanList><timeSpan><startTime>%3</startTime><endTime>%4</endTime></timeSpan></timeSpanList>\n"
        "<maxResults>40</maxResults>\n"
        "<searchResultPostion>0</searchResultPostion>\n" // the protocol spells it like this
        "</CMSearchDescription>\n")
        .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper())
        .arg(m_channel * 100 + 1)
        .arg(Recordings::formatTime(from), Recordings::formatTime(m_to));
    QNetworkReply *reply =
        IsapiRequest::searchRecordings(m_network, m_device, m_credentials, terms.toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        read(reply);
    });
}

RecordingSearch::Page RecordingSearch::parse(const QByteArray &xml)
{
    Page page;
    const auto results = IsapiMessages::records(xml, "CMSearchResult");
    if (results.isEmpty())
        return page;
    page.valid = true;
    page.more = results.first().value("responseStatusStrg") == u"MORE";
    for (const auto &item : IsapiMessages::records(xml, "searchMatchItem")) {
        const QString content = item.value("contentType");
        if (!content.isEmpty() && content != u"video")
            continue;
        static const QRegularExpression eventKinds(
            QStringLiteral("motion|vmd|alarm|event|edr|detection|smart"),
            QRegularExpression::CaseInsensitiveOption);
        const bool event = item.value("metadataDescriptor").contains(eventKinds);
        page.recordings.append({Recordings::parseTime(item.value("startTime")),
                                Recordings::parseTime(item.value("endTime")), event,
                                item.value("playbackURI")});
    }
    return page;
}

void RecordingSearch::read(QNetworkReply *reply)
{
    const int status = IsapiRequest::httpStatus(reply);
    const QByteArray body = reply->readAll();
    qCDebug(lcRecordings).noquote() << status << body;
    switch (status) {
    case 200: break;
    case 0:
        return finish(IsapiRequest::isUntrusted(reply) ? Error::Untrusted : Error::Unreachable);
    case 401: return finish(Error::LoginRejected);
    case 403: return finish(Error::NotAllowed);
    case 404:
    case 405:
    case 501: return finish(Error::NotSupported);
    default: return finish(Error::UnexpectedReply);
    }
    const Page page = parse(body);
    if (!page.valid)
        return finish(Error::UnexpectedReply);
    m_found += page.recordings;

    // The rest is asked for by time. That works with every firmware, unlike the position.
    QDateTime next = m_position;
    for (const Recording &recording : page.recordings) {
        if (recording.end.isValid())
            next = std::max(next, recording.end);
    }
    if (page.more && next > m_position && next < m_to && m_pages < 100)
        return request(next);
    finish(Error::None);
}

void RecordingSearch::finish(Error error)
{
    emit finished(error, Recordings::within(m_found, m_from, m_to));
}
