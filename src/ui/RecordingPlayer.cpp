#include "ui/RecordingPlayer.h"

#include "ui/LiveView.h"

#include <algorithm>

using State = VlcPlayer::State;

RecordingPlayer::RecordingPlayer(LiveView *view, GridView::AccessLookup lookup, QObject *parent)
    : QObject(parent), m_view(view), m_lookup(std::move(lookup))
{
    m_openTimer.setSingleShot(true);
    m_openTimer.setInterval(250);
    connect(&m_openTimer, &QTimer::timeout, this, &RecordingPlayer::open);
    m_tickTimer.setInterval(200);
    connect(&m_tickTimer, &QTimer::timeout, this, &RecordingPlayer::tick);
    connect(&m_view->player(), &VlcPlayer::stateChanged, this, &RecordingPlayer::playerChanged);
}

void RecordingPlayer::setCamera(const std::optional<Camera> &camera)
{
    m_playing = false;
    m_preview = false;
    close();
    m_view->dropPicture();
    m_camera = camera;
    m_recordings.clear();
    m_blocks.clear();
    emit stateChanged();
}

void RecordingPlayer::setRecordings(const QList<Recording> &recordings)
{
    m_recordings = recordings;
    m_blocks = Recordings::joined(recordings);
    // The recording that is being played may have grown.
    for (const Recording &block : std::as_const(m_blocks)) {
        if (m_blockEnd.isValid() && block.start <= m_position && m_position < block.end)
            m_blockEnd = block.end;
    }
}

void RecordingPlayer::play()
{
    if (m_playing || !m_camera)
        return;
    m_playing = true;
    m_preview = false;
    emit stateChanged();
    seek(m_position);
}

void RecordingPlayer::pause()
{
    if (!m_playing && !m_preview)
        return;
    m_playing = false;
    m_preview = false;
    m_view->holdPicture();
    close();
    emit stateChanged();
}

void RecordingPlayer::seek(const QDateTime &time)
{
    const auto block = std::ranges::find_if(m_blocks, [&](const Recording &b) { return time < b.end; });
    if (block == m_blocks.end()) {
        if (m_playing) {
            pause();
            emit finished();
        }
        return;
    }
    m_position = std::max(time, block->start);
    m_blockEnd = block->end;
    emit positionChanged();
    m_preview = !m_playing;
    m_view->holdPicture();
    close();
    m_openTimer.start();
    m_view->setIdleText(tr("Lädt …"));
}

void RecordingPlayer::setRate(double rate)
{
    tick(); // up to now the old speed counts
    if (rate != m_rate)
        applyRate(rate);
}

void RecordingPlayer::applyRate(double rate)
{
    m_rate = rate;
    m_view->player().setRate(rate);
    setAnchor();
    emit stateChanged();
}

StreamSource RecordingPlayer::source() const
{
    const auto access = m_lookup(m_camera->device);
    if (!access)
        return {};
    return Recordings::source(access->device, m_camera->channel, access->credentials, m_position,
                              m_blockEnd, m_recordings.isEmpty() ? QString() : m_recordings.first().uri);
}

void RecordingPlayer::open()
{
    const StreamSource stream = (m_playing || m_preview) && m_camera ? source() : StreamSource();
    if (stream.url.isEmpty())
        return;
    m_view->player().setRate(m_rate);
    m_view->player().open(stream);
}

void RecordingPlayer::close()
{
    m_openTimer.stop();
    m_tickTimer.stop();
    m_view->setIdleText({});
    m_view->player().close();
}

void RecordingPlayer::endPreview()
{
    if (!m_preview || m_view->player().state() != State::Playing)
        return;
    pause();
}

void RecordingPlayer::setAnchor()
{
    m_anchor = m_position;
    m_anchorStream = m_view->player().streamTime();
    m_sinceAnchor.start();
}

void RecordingPlayer::tick()
{
    if (m_view->player().state() != State::Playing || !m_tickTimer.isActive())
        return;
    const qint64 elapsed = m_sinceAnchor.elapsed();
    qint64 played = m_view->player().streamTime() - m_anchorStream;
    // Some devices send no usable time. Then it counts how long the stream has been running.
    const bool usable = m_anchorStream >= 0 && played >= 0 && played < elapsed * 10 + 5000
        && (elapsed < 3000 || played > elapsed / 20);
    if (!usable)
        played = elapsed;
    m_position = std::max(m_position, m_anchor.addMSecs(played));

    if (m_rate > 1 && elapsed > 5000 && double(played) < double(elapsed) * (1 + (m_rate - 1) * 0.3)) {
        applyRate(1);
        emit rateRejected();
    }
    if (m_position >= m_blockEnd)
        advance();
    else
        emit positionChanged();
}

void RecordingPlayer::advance()
{
    seek(m_blockEnd); // the end does not belong to the block anymore
}

void RecordingPlayer::playerChanged()
{
    const VlcPlayer &player = m_view->player();
    if (player.state() == State::Playing) {
        m_view->dropPicture();
        if (m_preview) {
            // The first picture has to reach the screen before it can be kept.
            QTimer::singleShot(400, this, &RecordingPlayer::endPreview);
            return;
        }
        setAnchor();
        m_tickTimer.start();
    } else if (player.state() == State::Failed && player.error() == VlcPlayer::Error::LoginRejected) {
        m_playing = false;
        m_preview = false;
        m_tickTimer.stop();
        if (m_camera)
            emit loginRejected(m_camera->device);
    } else if (player.state() == State::Reconnecting && (m_playing || m_preview)) {
        const bool wasRunning = m_tickTimer.isActive();
        m_tickTimer.stop();
        // Recorders just stop sending at the end, often a little early.
        if (wasRunning && m_position.secsTo(m_blockEnd) <= 10) {
            // Not from inside the player's own signal.
            QMetaObject::invokeMethod(this, &RecordingPlayer::advance, Qt::QueuedConnection);
            return;
        }
        m_view->player().setNextSource(source()); // go on where it stopped
    }
    emit stateChanged();
}
