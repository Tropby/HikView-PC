#include "core/Recording.h"

#include <QTimeZone>

#include <algorithm>

QDateTime Recordings::parseTime(const QString &text)
{
    QDateTime time = QDateTime::fromString(text.left(19), QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    time.setTimeZone(QTimeZone::UTC);
    return time;
}

QString Recordings::formatTime(const QDateTime &time)
{
    return time.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")) + u'Z';
}

QList<Recording> Recordings::within(QList<Recording> recordings, const QDateTime &from,
                                    const QDateTime &to)
{
    for (Recording &recording : recordings) {
        recording.start = std::max(recording.start, from);
        recording.end = std::min(recording.end, to);
    }
    recordings.removeIf([](const Recording &r) {
        return !r.start.isValid() || !r.end.isValid() || r.start >= r.end;
    });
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

StreamSource Recordings::source(const Device &device, int channel, const Credentials &credentials,
                                const QDateTime &from, const QDateTime &to, const QString &example)
{
    // Most devices write 20261229T080000Z, some 2026-12-29T08:00:00Z.
    const bool dashed = example.contains(QStringLiteral("starttime=")) && example.section(QStringLiteral("starttime="), 1).left(5).endsWith(u'-');
    const auto text = [&](const QDateTime &time) {
        return dashed ? formatTime(time) : time.toString(QStringLiteral("yyyyMMddTHHmmss")) + u'Z';
    };
    StreamSource source = device.stream(channel, false, credentials);
    source.url.setPath(QStringLiteral("/Streaming/tracks/%1").arg(channel * 100 + 1));
    source.url.setQuery(QStringLiteral("starttime=%1&endtime=%2").arg(text(from), text(to)));
    source.recording = true;
    return source;
}
