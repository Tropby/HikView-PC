#include "ui/Exporter.h"

#include <QFile>

#include <utility>

namespace {

constexpr double downloadShare = 0.9; // of the progress; converting is quick

} // namespace

Exporter::Exporter(const ExportJob &job, const Device &device, const Credentials &credentials,
                   QObject *parent)
    : QObject(parent), m_job(job), m_device(device), m_credentials(credentials)
    , m_downloadFile(job.file + QStringLiteral(".download"))
{
}

Exporter::~Exporter()
{
    // Both keep their file open.
    delete m_download;
    delete m_recorder;
    QFile::remove(m_downloadFile);
}

void Exporter::start()
{
    m_download = new RecordingDownload(m_device, m_credentials, m_job.camera.channel, m_job.from,
                                       m_job.to, m_job.recordings, m_downloadFile, this);
    connect(m_download, &RecordingDownload::progressChanged, this, &Exporter::progressChanged);
    connect(m_download, &RecordingDownload::finished, this, &Exporter::downloaded,
            Qt::QueuedConnection);
    m_download->start();
}

StreamSource Exporter::playedSource() const
{
    return Recordings::source(m_device, m_job.camera.channel, m_credentials, m_job.from, m_job.to,
                              m_job.recordings.isEmpty() ? QString() : m_job.recordings.first().uri);
}

double Exporter::progress() const
{
    if (m_download)
        return downloadShare * m_download->progress();
    const double recorded = m_recorder ? m_recorder->progress() : 0;
    return m_converting ? downloadShare + (1 - downloadShare) * recorded : recorded;
}

void Exporter::downloaded(RecordingDownload::Error error)
{
    std::exchange(m_download, nullptr)->deleteLater();
    switch (error) {
    case RecordingDownload::Error::CannotWrite: emit finished(Error::CannotWrite); return;
    case RecordingDownload::Error::LoginRejected: emit finished(Error::LoginRejected); return;
    case RecordingDownload::Error::NotOffered: break;
    case RecordingDownload::Error::None: {
        m_converting = true;
        StreamSource source;
        source.url = QUrl::fromLocalFile(m_downloadFile);
        return record(source);
    }
    }
    record(playedSource());
}

void Exporter::record(const StreamSource &source)
{
    if (!m_converting)
        QFile::remove(m_downloadFile);
    m_recorder = new VlcRecorder(source, std::chrono::seconds(m_job.from.secsTo(m_job.to)),
                                 m_job.file, this);
    connect(m_recorder, &VlcRecorder::progressChanged, this, &Exporter::progressChanged);
    connect(m_recorder, &VlcRecorder::finished, this, [this](Error error) {
        std::exchange(m_recorder, nullptr)->deleteLater();
        if (std::exchange(m_converting, false) && error != Error::None && error != Error::CannotWrite) {
            // What the device sent is of no use.
            return record(playedSource());
        }
        QFile::remove(m_downloadFile);
        emit finished(error);
    }, Qt::QueuedConnection);
    m_recorder->start();
    emit progressChanged();
}
