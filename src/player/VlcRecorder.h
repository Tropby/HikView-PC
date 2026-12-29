#pragma once

#include "core/StreamSource.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <memory>
#include <mutex>

struct libvlc_instance_t;
struct libvlc_media_player_t;
struct libvlc_event_t;

// Saves one stream of known length, or a downloaded MPEG program stream, as an MP4 file. The picture is copied as it is, without
// any loss; only the sound is converted, because MP4 does not know the one of most cameras.
//
// The file has its final name only once it is complete.
class VlcRecorder : public QObject
{
    Q_OBJECT

public:
    enum class Error { None, EngineFailed, CannotWrite, LoginRejected, NoData, Interrupted };
    Q_ENUM(Error)

    VlcRecorder(const StreamSource &source, std::chrono::seconds length, const QString &file,
                QObject *parent = nullptr);
    // Cancels; waits a few seconds at most, processing events meanwhile.
    ~VlcRecorder() override;

    void start();
    double progress() const { return m_progress; } // 0 to 1
    void setPatience(std::chrono::milliseconds time) { m_patience = time; }

signals:
    void progressChanged();
    // Interrupted: the file exists, but it is shorter than wanted.
    void finished(VlcRecorder::Error error);

private:
    static void onVlcEvent(const libvlc_event_t *event, void *self);
    void supervise();
    void stop(Error error);
    void complete();

    StreamSource m_source;
    std::chrono::milliseconds m_length;
    QString m_file;
    QString m_partFile;
    std::chrono::milliseconds m_patience{15'000};

    struct Alive
    {
        std::mutex mutex;
        bool yes = true;
    };
    std::shared_ptr<Alive> m_alive = std::make_shared<Alive>();
    libvlc_instance_t *m_vlc = nullptr;
    libvlc_media_player_t *m_player = nullptr;
    QTimer m_superviseTimer;
    QElapsedTimer m_sinceData;
    QElapsedTimer m_sinceFirstData;
    int m_bytes = 0;
    double m_progress = 0;
    bool m_stopping = false;
    bool m_done = false;
    Error m_error = Error::None;
};
