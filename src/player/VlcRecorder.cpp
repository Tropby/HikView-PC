#include "player/VlcRecorder.h"

#include <vlc/vlc.h>

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#include <algorithm>
#include <array>
#include <thread>

using namespace std::chrono_literals;

VlcRecorder::VlcRecorder(const StreamSource &source, std::chrono::seconds length,
                         const QString &file, QObject *parent)
    : QObject(parent), m_source(source), m_length(length), m_file(QDir::fromNativeSeparators(file))
    , m_partFile(m_file + QStringLiteral(".part"))
{
    m_superviseTimer.setInterval(200ms);
    connect(&m_superviseTimer, &QTimer::timeout, this, &VlcRecorder::supervise);
}

VlcRecorder::~VlcRecorder()
{
    blockSignals(true);
    if (!m_vlc)
        return;
    stop(Error::NoData); // an unfinished file is of no use
    QElapsedTimer waited;
    waited.start();
    while (!m_done && waited.durationElapsed() < 5s) {
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QThread::msleep(5);
    }
    const std::lock_guard lock(m_alive->mutex);
    m_alive->yes = false;
}

void VlcRecorder::start()
{
    // libVLC would not tell why it cannot write.
    QFile part(m_partFile);
    if (!part.open(QIODevice::WriteOnly)) {
        emit finished(Error::CannotWrite);
        return;
    }
    part.close();

    const std::array args{"--quiet", "--no-osd", "--no-spu"};
    m_vlc = libvlc_new(int(args.size()), args.data());
    libvlc_media_t *media = m_vlc
        ? libvlc_media_new_location(m_vlc, m_source.url.toEncoded().constData()) : nullptr;
    if (!media)
        return stop(Error::EngineFailed);

    // Asked for a login although it was given one: it was refused. Never try again.
    libvlc_dialog_cbs callbacks{};
    callbacks.pf_display_login = [](void *self, libvlc_dialog_id *id, const char *, const char *,
                                    const char *, bool) {
        auto *recorder = static_cast<VlcRecorder *>(self);
        QMetaObject::invokeMethod(recorder, [recorder] { recorder->stop(Error::LoginRejected); },
                                  Qt::QueuedConnection);
        libvlc_dialog_dismiss(id);
    };
    callbacks.pf_cancel = [](void *, libvlc_dialog_id *id) { libvlc_dialog_dismiss(id); };
    libvlc_dialog_set_callbacks(m_vlc, &callbacks, this);

    const auto addOption = [media](const QString &option) {
        libvlc_media_add_option(media, option.toUtf8().constData());
    };
    QString target = m_partFile;
    target.replace(u'\'', QStringLiteral("\\'"));
    addOption(QStringLiteral(":sout=#transcode{acodec=mp4a,ab=64,channels=1,samplerate=16000}"
                             ":std{access=file,mux=mp4,dst='%1'}").arg(target));
    addOption(QStringLiteral(":rtsp-tcp"));
    addOption(QStringLiteral(":network-caching=1000"));
    if (m_source.url.isLocalFile())
        addOption(QStringLiteral(":demux=ps"));
    if (!m_source.user.isEmpty()) {
        addOption(QStringLiteral(":rtsp-user=") + m_source.user);
        addOption(QStringLiteral(":rtsp-pwd=") + m_source.password);
    }
    m_player = libvlc_media_player_new_from_media(media);
    libvlc_media_release(media);
    if (!m_player)
        return stop(Error::EngineFailed);

    libvlc_event_manager_t *events = libvlc_media_player_event_manager(m_player);
    libvlc_event_attach(events, libvlc_MediaPlayerEncounteredError, &VlcRecorder::onVlcEvent, this);
    libvlc_event_attach(events, libvlc_MediaPlayerEndReached, &VlcRecorder::onVlcEvent, this);
    if (libvlc_media_player_play(m_player) != 0)
        return stop(Error::EngineFailed);
    m_sinceData.start();
    m_superviseTimer.start();
}

// Runs on a libVLC thread.
void VlcRecorder::onVlcEvent(const libvlc_event_t *event, void *self)
{
    auto *recorder = static_cast<VlcRecorder *>(self);
    const bool failed = event->type == libvlc_MediaPlayerEncounteredError;
    QMetaObject::invokeMethod(recorder, [recorder, failed] {
        if (failed || recorder->m_bytes == 0)
            return recorder->stop(Error::NoData);
        if (recorder->m_source.url.isLocalFile())
            return recorder->stop(Error::None);
        // Recorders often end a little early. Everything else is a broken connection.
        const auto missing = recorder->m_length * (1 - recorder->m_progress);
        recorder->stop(missing > 10s && recorder->m_progress < 0.95 ? Error::Interrupted : Error::None);
    }, Qt::QueuedConnection);
}

void VlcRecorder::supervise()
{
    libvlc_media_stats_t stats{};
    if (libvlc_media_t *media = libvlc_media_player_get_media(m_player)) {
        libvlc_media_get_stats(media, &stats);
        libvlc_media_release(media);
    }
    const int bytes = stats.i_demux_read_bytes + stats.i_read_bytes;
    if (bytes != m_bytes) {
        if (!m_sinceFirstData.isValid())
            m_sinceFirstData.start();
        m_bytes = bytes;
        m_sinceData.start();
    } else if (m_sinceData.durationElapsed() > m_patience) {
        return stop(m_bytes > 0 ? Error::Interrupted : Error::NoData);
    }
    if (!m_sinceFirstData.isValid())
        return;
    // Recorders send at normal speed; the time in the stream is not reliable everywhere.
    const double progress = m_source.url.isLocalFile()
        ? std::clamp(double(libvlc_media_player_get_position(m_player)), 0.0, 1.0)
        : std::min(1.0, double(m_sinceFirstData.elapsed()) / double(m_length.count()));
    if (progress != m_progress) {
        m_progress = progress;
        emit progressChanged();
    }
    // Normally the recorder ends the stream itself.
    if (!m_source.url.isLocalFile() && m_sinceFirstData.durationElapsed() > m_length + 3s)
        stop(Error::None);
}

void VlcRecorder::stop(Error error)
{
    if (m_stopping)
        return;
    m_stopping = true;
    m_error = error;
    m_superviseTimer.stop();
    if (m_player) {
        libvlc_event_manager_t *events = libvlc_media_player_event_manager(m_player);
        libvlc_event_detach(events, libvlc_MediaPlayerEncounteredError, &VlcRecorder::onVlcEvent, this);
        libvlc_event_detach(events, libvlc_MediaPlayerEndReached, &VlcRecorder::onVlcEvent, this);
    }
    if (m_vlc)
        libvlc_dialog_set_callbacks(m_vlc, nullptr, nullptr);
    // Finishing the file takes a while, and stopping may block on the network, even for longer
    // than the destructor waits.
    std::thread([this, alive = m_alive, player = m_player, vlc = m_vlc] {
        if (player) {
            libvlc_media_player_stop(player);
            libvlc_media_player_release(player);
        }
        if (vlc)
            libvlc_release(vlc);
        const std::lock_guard lock(alive->mutex);
        if (alive->yes)
            QMetaObject::invokeMethod(this, &VlcRecorder::complete, Qt::QueuedConnection);
    }).detach();
}

void VlcRecorder::complete()
{
    m_done = true;
    const bool usable = m_error == Error::None || m_error == Error::Interrupted;
    if (!usable || QFileInfo(m_partFile).size() == 0) {
        QFile::remove(m_partFile);
        if (usable)
            m_error = Error::NoData;
    } else if ((QFile::exists(m_file) && !QFile::remove(m_file)) || !QFile::rename(m_partFile, m_file)) {
        m_error = Error::CannotWrite;
    }
    emit finished(m_error);
}
