#pragma once

#include "core/Device.h"

#include <QDateTime>
#include <QList>

#include <optional>

// A piece of video on a recorder.
//
// All times are those of the recorder's own clock. They are kept as UTC only so that
// calculating with them never runs into a change to or from summer time.
struct Recording
{
    QDateTime start;
    QDateTime end;
    bool event = false; // triggered by motion or an alarm
    QString uri = {};   // how the recorder itself addresses it

    bool operator==(const Recording &) const = default;
};

namespace Recordings {

// "2026-12-29T08:00:00Z"; what follows the seconds is ignored, see above.
QDateTime parseTime(const QString &text);
QString formatTime(const QDateTime &time);

// Sorted, cut to the given period and without duplicates.
QList<Recording> within(QList<Recording> recordings, const QDateTime &from, const QDateTime &to);
// Joins what follows without a gap, so that it can be played in one go.
QList<Recording> joined(const QList<Recording> &recordings);

// Address for playing a period. The example is an address from the recorder, whose way of
// writing the time is taken over.
StreamSource source(const Device &device, int channel, const Credentials &credentials,
                    const QDateTime &from, const QDateTime &to, const QString &example = {});

// The same address as the web server of the device wants it for a download.
QString address(const Device &device, int channel, const QDateTime &from, const QDateTime &to,
                const QString &example = {});

// What an address from the recorder tells about the file on its disk.
struct File
{
    QDateTime start;
    QDateTime end;
    qint64 bytes = 0;
    bool named = false; // can be downloaded by its name
};
std::optional<File> fileOf(const QString &uri);

} // namespace Recordings
