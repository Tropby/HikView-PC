#include "core/Recording.h"

#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>

QDateTime Recordings::parseTime(const QString &text)
{
    // Not read as one: some local times do not exist, and Qt would move them.
    const QDate date = QDate::fromString(text.left(10), Qt::ISODate);
    const QTime time = QTime::fromString(text.mid(11, 8), QStringLiteral("HH:mm:ss"));
    return date.isValid() && time.isValid() ? QDateTime(date, time, QTimeZone::UTC) : QDateTime();
}

QString Recordings::formatTime(const QDateTime &time)
{
    return time.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) + u'Z';
}

QList<Recording> Recordings::within(QList<Recording> recordings, const QDateTime &from,
                                    const QDateTime &to)
{
    recordings.removeIf([](const Recording &r) { return !r.start.isValid() || !r.end.isValid(); });
    for (Recording &recording : recordings) {
        recording.start = std::max(recording.start, from);
        recording.end = std::min(recording.end, to);
    }
    recordings.removeIf([](const Recording &r) { return r.start >= r.end; });
    std::ranges::stable_sort(recordings, {}, &Recording::start);
    const auto same = std::ranges::unique(recordings, [](const Recording &a, const Recording &b) {
        return a.start == b.start && a.end == b.end;
    });
    recordings.erase(same.begin(), same.end());
    return recordings;
}

QList<Recording> Recordings::joined(const QList<Recording> &recordings)
{
    constexpr int gap = 2; // seconds; files of a continuous recording rarely fit exactly
    QList<Recording> result;
    for (const Recording &recording : recordings) {
        if (!result.isEmpty() && result.last().end.secsTo(recording.start) <= gap)
            result.last().end = std::max(result.last().end, recording.end);
        else
            result.append(recording);
    }
    return result;
}

namespace {

// Most devices write 20261229T080000Z, some 2026-12-29T08:00:00Z.
QString period(const QDateTime &from, const QDateTime &to, const QString &example)
{
    const QString start = example.section(QStringLiteral("starttime="), 1);
    const bool dashed = start.left(5).endsWith(u'-');
    const auto text = [&](const QDateTime &time) {
        return dashed ? Recordings::formatTime(time)
                      : time.toString(QStringLiteral("yyyyMMddTHHmmss")) + u'Z';
    };
    return QStringLiteral("starttime=%1&endtime=%2").arg(text(from), text(to));
}

} // namespace

StreamSource Recordings::source(const Device &device, int channel, const Credentials &credentials,
                                const QDateTime &from, const QDateTime &to, const QString &example)
{
    StreamSource source = device.stream(channel, false, credentials);
    source.url.setPath(QStringLiteral("/Streaming/tracks/%1").arg(channel * 100 + 1));
    source.url.setQuery(period(from, to, example));
    source.recording = true;
    return source;
}

QString Recordings::address(const Device &device, int channel, const QDateTime &from,
                            const QDateTime &to, const QString &example)
{
    const QString base = example.startsWith(QStringLiteral("rtsp://"))
        ? example.section(u'?', 0, 0)
        : QStringLiteral("rtsp://%1/Streaming/tracks/%2/").arg(device.host).arg(channel * 100 + 1);
    return base + u'?' + period(from, to, example);
}

std::optional<Recordings::File> Recordings::fileOf(const QString &uri)
{
    const QUrlQuery query(uri.section(u'?', 1));
    const auto time = [&](const QString &name) {
        QString text = query.queryItemValue(name, QUrl::FullyDecoded);
        if (text.size() >= 15 && text.at(8) == u'T') { // 20261229T080000Z
            for (const int position : {13, 11})
                text.insert(position, u':');
            for (const int position : {6, 4})
                text.insert(position, u'-');
        }
        return parseTime(text);
    };
    const File file{time(QStringLiteral("starttime")), time(QStringLiteral("endtime")),
                    query.queryItemValue(QStringLiteral("size")).toLongLong(),
                    query.hasQueryItem(QStringLiteral("name"))};
    return file.start.isValid() ? std::optional(file) : std::nullopt;
}
