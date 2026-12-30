#pragma once

#include "core/Recording.h"
#include "isapi/ProgramStreamFilter.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>

// Downloads a period of a channel as fast as the network and the device allow. The result is an
// MPEG program stream, see ProgramStreamFilter.
//
// Some devices send exactly the period. Others only know whole files; of those the rest is thrown
// away on arrival.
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

    // The recordings are those the recorder has found for the period.
    RecordingDownload(const Device &device, const Credentials &credentials, int channel,
                      const QDateTime &from, const QDateTime &to, const QList<Recording> &recordings,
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
    void dropReply();
    void periodRefused();
    void requestFile();
    void fileCompleted();
    void completed();
    bool isWholeFile(qint64 bytes) const;
    void finish(Error error);

    Device m_device;
    Credentials m_credentials;
    int m_channel;
    QDateTime m_from;
    QDateTime m_to;
    QDateTime m_doneUntil; // by the files so far
    QString m_example; // address from the recorder, see Recordings::source()
    QStringList m_files; // the same for every file on its disk that contains something of the period
    int m_current = -1;   // the one that is being downloaded; -1: asking for the period
    QFile m_file;
    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    bool m_post = false;
    ProgramStreamFilter m_filter;
    qint64 m_received = 0; // bytes
    std::chrono::milliseconds m_before{0}; // covered by earlier requests
    int m_requests = 0;
};
