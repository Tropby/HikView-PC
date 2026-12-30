#pragma once

#include <QString>
#include <QUrl>

// Address of an RTSP stream. Credentials are kept apart from the URL, so the URL is
// always safe to show or log.
struct StreamSource
{
    QUrl url;
    QString user;
    QString password;
    bool subStream = false; // small picture, needs little computing power
    bool recording = false; // not live, so a delay does not matter
    double speed = 1;       // of a recording; other than 1 is without sound

    // Hikvision numbering: channel 1 main stream = 101, channel 2 sub stream = 202.
    static QString channelPath(int channel, bool subStream);
};
