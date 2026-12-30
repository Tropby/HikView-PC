#pragma once

#include "core/Camera.h"
#include "core/Recording.h"
#include "isapi/RecordingDownload.h"
#include "player/VlcRecorder.h"

#include <QObject>

// A period of a camera that is to be saved as a file.
struct ExportJob
{
    Camera camera;
    QDateTime from;
    QDateTime to;
    QList<Recording> recordings; // those found by the recorder in this period
    QString file;
};

// Saves a period as an MP4 file: downloads and converts it, which is fast. If the device does not
// offer that, the period is recorded while the device plays it, which takes as long as it lasts.
class Exporter : public QObject
{
    Q_OBJECT

public:
    using Error = VlcRecorder::Error;

    Exporter(const ExportJob &job, const Device &device, const Credentials &credentials,
             QObject *parent = nullptr);
    ~Exporter() override; // cancels and removes what is unfinished

    void start();
    double progress() const; // 0 to 1
    bool isSlow() const { return !m_download && !m_converting; }

signals:
    void progressChanged();
    void finished(VlcRecorder::Error error);

private:
    void downloaded(RecordingDownload::Error error);
    void record(const StreamSource &source);
    StreamSource playedSource() const; // at normal speed

    ExportJob m_job;
    Device m_device;
    Credentials m_credentials;
    QString m_downloadFile;
    RecordingDownload *m_download = nullptr;
    VlcRecorder *m_recorder = nullptr;
    bool m_converting = false;
};
