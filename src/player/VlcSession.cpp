#include "player/VlcSession.h"

#include "player/SpeedRelay.h"

#include <vlc/vlc.h>

#include <QEvent>

#include <algorithm>
#include <array>
#include <thread>

namespace {

constexpr std::array watchedEvents{
    libvlc_MediaPlayerPlaying,
    libvlc_MediaPlayerEncounteredError,
    libvlc_MediaPlayerEndReached,
};

// Native child window for the video that always fills its host.
class Surface : public QWidget
{
public:
    explicit Surface(QWidget *host) : QWidget(host)
    {
        // Makes the ancestors native too. Otherwise Qt leaves the video behind when an
        // ancestor is moved without being resized, and it covers the wrong tile.
        setAttribute(Qt::WA_NativeWindow);
        setGeometry(host->rect());
        host->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize && watched == parentWidget())
            setGeometry(parentWidget()->rect());
        return QWidget::eventFilter(watched, event);
    }
};

} // namespace

VlcSession::VlcSession(const StreamSource &source, bool muted, QWidget *host)
    : m_source(source), m_muted(muted), m_surface(new Surface(host))
{
}

VlcSession::~VlcSession()
{
    delete m_surface;
}

bool VlcSession::start()
{
    const std::array args{"--quiet", "--no-video-title-show", "--no-osd", "--no-spu"};
    m_vlc = libvlc_new(int(args.size()), args.data());
    if (!m_vlc)
        return false;
    installLoginHandler();

    QUrl url = m_source.url;
    if (m_source.speed > 1) {
        auto *relay = new SpeedRelay(url.host(), quint16(url.port(554)), m_source.speed, this);
        connect(relay, &SpeedRelay::refused, this, [this] {
            if (!m_retired)
                emit speedRefused();
        });
        const quint16 port = relay->listen();
        if (port == 0)
            return false;
        url.setHost(QStringLiteral("127.0.0.1"));
        url.setPort(port);
    }
    libvlc_media_t *media = libvlc_media_new_location(m_vlc, url.toEncoded().constData());
    if (!media)
        return false;
    const auto addOption = [media](const QString &option) {
        libvlc_media_add_option(media, option.toUtf8().constData());
    };
    addOption(QStringLiteral(":rtsp-tcp"));
    addOption(m_source.recording ? QStringLiteral(":network-caching=1000")
                                 : QStringLiteral(":network-caching=300"));
    // By default every stream gets a thread per processor core, which costs more than twice
    // the computing power when many small pictures are decoded at the same time.
    if (m_source.subStream)
        addOption(QStringLiteral(":avcodec-threads=1"));
    if (!m_source.user.isEmpty()) {
        addOption(QStringLiteral(":rtsp-user=") + m_source.user);
        addOption(QStringLiteral(":rtsp-pwd=") + m_source.password);
    }

    m_player = libvlc_media_player_new_from_media(media);
    libvlc_media_release(media);
    if (!m_player)
        return false;

    // Leave mouse and keyboard to Qt.
    libvlc_video_set_mouse_input(m_player, 0);
    libvlc_video_set_key_input(m_player, 0);
    libvlc_media_player_set_hwnd(m_player, reinterpret_cast<void *>(m_surface->winId()));

    libvlc_event_manager_t *events = libvlc_media_player_event_manager(m_player);
    for (const auto type : watchedEvents)
        libvlc_event_attach(events, type, &VlcSession::onVlcEvent, this);

    return libvlc_media_player_play(m_player) == 0;
}

void VlcSession::retire()
{
    if (m_retired.exchange(true))
        return;
    if (m_surface)
        m_surface->hide();

    // While stopping, libVLC destroys its video window, which needs a running event loop
    // on this thread. Waiting here instead would deadlock.
    std::thread([this] {
        if (m_player) {
            libvlc_media_player_stop(m_player);
            libvlc_media_player_release(m_player);
        }
        if (m_vlc)
            libvlc_release(m_vlc);
        QMetaObject::invokeMethod(this, &QObject::deleteLater, Qt::QueuedConnection);
    }).detach();
}

void VlcSession::setMuted(bool muted)
{
    m_muted = muted;
    if (!m_player)
        return;
    // Windows mutes the whole program at once, so silent streams drop their audio track instead.
    int track = -1;
    if (!muted) {
        libvlc_track_description_t *tracks = libvlc_audio_get_track_description(m_player);
        for (const auto *t = tracks; t && track == -1; t = t->p_next)
            track = t->i_id;
        libvlc_track_description_list_release(tracks);
        libvlc_audio_set_mute(m_player, 0);
    }
    libvlc_audio_set_track(m_player, track);
}

VlcSession::Pixels VlcSession::pixels() const
{
    Pixels result;
    libvlc_media_t *media = m_player ? libvlc_media_player_get_media(m_player) : nullptr;
    if (!media)
        return result;
    libvlc_media_track_t **tracks = nullptr;
    const unsigned count = libvlc_media_tracks_get(media, &tracks);
    for (unsigned i = 0; i < count; ++i) {
        if (tracks[i]->i_type != libvlc_track_video)
            continue;
        const libvlc_video_track_t &video = *tracks[i]->video;
        result.count = QSize(int(video.i_width), int(video.i_height));
        if (video.i_sar_num > 0 && video.i_sar_den > 0)
            result.shape = double(video.i_sar_num) / video.i_sar_den;
        break;
    }
    if (count > 0)
        libvlc_media_tracks_release(tracks, count);
    libvlc_media_release(media);
    return result;
}

QSizeF VlcSession::pictureSize() const
{
    const Pixels size = pixels();
    return {size.count.width() * size.shape, double(size.count.height())};
}

// The graphics card enlarges the section. A larger window would show the same, but needs
// memory for the whole enlarged picture.
void VlcSession::setSection(const QRectF &section)
{
    QByteArray crop;
    const QSize size = pixels().count;
    if (!section.isEmpty() && !size.isEmpty()) {
        const auto cut = [](double from, double length, int all) {
            const int count = std::clamp(qRound(length * all), 1, all);
            const int before = std::clamp(qRound(from * all), 0, all - count);
            return std::pair(before, all - count - before);
        };
        const auto [left, right] = cut(section.x(), section.width(), size.width());
        const auto [top, bottom] = cut(section.y(), section.height(), size.height());
        // What to cut off at each edge. libVLC 3 also accepts a size with a position, but
        // takes the size for the right and bottom edge.
        crop = QByteArray::number(left) + '+' + QByteArray::number(top) + '+'
            + QByteArray::number(right) + '+' + QByteArray::number(bottom);
    }
    if (!m_player || crop == m_crop)
        return;
    m_crop = crop;
    libvlc_video_set_crop_geometry(m_player, crop.isEmpty() ? nullptr : crop.constData());
}

void VlcSession::showVideo()
{
    setMuted(m_muted);
    if (m_surface)
        m_surface->show();
}

qint64 VlcSession::streamTime() const
{
    return m_player ? libvlc_media_player_get_time(m_player) : -1;
}

int VlcSession::decodedPictures() const
{
    libvlc_media_t *media = m_player ? libvlc_media_player_get_media(m_player) : nullptr;
    if (!media)
        return 0;
    libvlc_media_stats_t stats{};
    const bool ok = libvlc_media_get_stats(media, &stats);
    libvlc_media_release(media);
    return ok ? stats.i_decoded_video : 0;
}

// Runs on a libVLC thread. The queued call is safe because the session outlives the player.
void VlcSession::post(void (VlcSession::*signal)())
{
    QMetaObject::invokeMethod(this, [this, signal] {
        if (!m_retired)
            emit (this->*signal)();
    }, Qt::QueuedConnection);
}

void VlcSession::onVlcEvent(const libvlc_event_t *event, void *self)
{
    auto *session = static_cast<VlcSession *>(self);
    switch (event->type) {
    case libvlc_MediaPlayerPlaying:
        session->m_opened = true;
        break;
    case libvlc_MediaPlayerEncounteredError:
        session->post(&VlcSession::failed);
        break;
    case libvlc_MediaPlayerEndReached:
        session->post(&VlcSession::ended);
        break;
    default:
        break;
    }
}

// libVLC asks for a login once the device has refused the credentials it was given. The
// request is dismissed right away: every further attempt could lock the account.
void VlcSession::installLoginHandler()
{
    libvlc_dialog_cbs callbacks{};
    callbacks.pf_display_login = [](void *self, libvlc_dialog_id *id, const char *, const char *,
                                    const char *, bool) {
        static_cast<VlcSession *>(self)->post(&VlcSession::loginRequested);
        libvlc_dialog_dismiss(id);
    };
    callbacks.pf_cancel = [](void *, libvlc_dialog_id *id) { libvlc_dialog_dismiss(id); };
    libvlc_dialog_set_callbacks(m_vlc, &callbacks, this);
}
