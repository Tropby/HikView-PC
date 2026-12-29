#pragma once

#include "core/Recording.h"
#include "isapi/ProgramStreamFilter.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>

// Downloads a period of a channel as fast as the network and the device allow. The result is an
// MPEG program stream, see ProgramStreamFilter.
class RecordingDownload : public QObject
{
    Q_OBJECT

public:
    enum class Error {
        None,
        CannotWrite,
        LoginRejected,
        NotOffered, // the device does not send this period, or not in a usable way
    };
    Q_ENUM(Error)

    // The example is an address from the recorder, see Recordings::source().
    RecordingDownload(const Device &device, const Credentials &credentials, int channel,
                      const QDateTime &from, const QDateTime &to, const QString &example,
                      const QString &file, QObject *parent = nullptr);
    ~RecordingDownload() override; // cancels; the file is left to the caller

    void start();
    double progress() const; // 0 to 1

signals:
    void progressChanged();
    void finished(RecordingDownload::Error error);

private:
    void request(bool post);
    void receive();
    void completed();
    bool isWholeFile(qint64 bytes) const;
    void finish(Error error);

    Device m_device;
    Credentials m_credentials;
    int m_channel;
    QDateTime m_from;
    QDateTime m_to;
    QString m_example;
    QFile m_file;
    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    bool m_post = false;
    ProgramStreamFilter m_filter;
    qint64 m_received = 0; // bytes
    std::chrono::milliseconds m_before{0}; // covered by earlier requests
    int m_requests = 0;
};
