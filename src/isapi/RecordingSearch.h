#pragma once

#include "core/Recording.h"

#include <QNetworkAccessManager>
#include <QObject>

// Asks a recorder, or a camera with a memory card, once for the recordings of a channel.
class RecordingSearch : public QObject
{
    Q_OBJECT

public:
    enum class Error {
        None,
        Unreachable,
        Untrusted,    // another certificate than the one the user has confirmed
        LoginRejected,
        NotAllowed,   // the account may not play recordings
        NotSupported, // the device does not know recordings
        UnexpectedReply,
    };
    Q_ENUM(Error)

    RecordingSearch(const Device &device, const Credentials &credentials, int channel,
                    const QDateTime &from, const QDateTime &to, QObject *parent = nullptr);

    void start();

    struct Page
    {
        QList<Recording> recordings;
        bool more = false;
        bool valid = false;
    };
    static Page parse(const QByteArray &xml);

signals:
    void finished(RecordingSearch::Error error, const QList<Recording> &recordings);

private:
    void request(const QDateTime &from);
    void read(QNetworkReply *reply);
    void finish(Error error);

    Device m_device;
    Credentials m_credentials;
    int m_channel;
    QDateTime m_from;
    QDateTime m_to;
    QDateTime m_position; // where the current page starts
    int m_pages = 0;
    QList<Recording> m_found;
    QNetworkAccessManager m_network;
};
