#include "ui/RecordingTrack.h"

#include "ui/LiveView.h"

#include <QTimer>

#include <algorithm>

using State = VlcPlayer::State;

RecordingTrack::RecordingTrack(LiveView *view, GridView::AccessLookup lookup, QObject *parent)
    : QObject(parent), m_view(view), m_lookup(std::move(lookup))
{
    connect(&m_view->player(), &VlcPlayer::stateChanged, this, &RecordingTrack::playerChanged);
}

RecordingTrack::~RecordingTrack()
{
    m_view->player().disconnect(this);
    m_view->player().close();
}

void RecordingTrack::setCamera(const std::optional<Camera> &camera)
{
    stop();
    m_view->dropPicture();
    m_camera = camera;
    m_recordings.clear();
    m_blocks.clear();
    m_doneUntil = {};
}

void RecordingTrack::setRecordings(const QList<Recording> &recordings)
{
    m_recordings = recordings;
    m_blocks = Recordings::joined(recordings);
    // The recording that is being played may have grown.
    for (const Recording &block : std::as_const(m_blocks)) {
        if (isOpen() && block.start <= m_position && m_position < block.end)
            m_blockEnd = block.end;
    }
}

void RecordingTrack::setMessage(const QString &text)
{
    if (text == m_message)
        return;
    m_message = text;
    if (!isOpen())
        m_view->setIdleText(text);
}

QDateTime RecordingTrack::playableFrom(const QDateTime &time) const
{
    const QDateTime from = m_doneUntil.isValid() ? std::max(time, m_doneUntil) : time;
    for (const Recording &block : m_blocks) {
        if (from.msecsTo(block.end) > 1000) // less is not worth a connection
            return std::max(block.start, from);
    }
    return {};
}

StreamSource RecordingTrack::source() const
{
    const auto access = m_camera ? m_lookup(m_camera->device) : std::nullopt;
    if (!access)
        return {};
    return Recordings::source(access->device, m_camera->channel, access->credentials, m_position,
                              m_blockEnd, m_recordings.isEmpty() ? QString() : m_recordings.first().uri);
}

void RecordingTrack::start(const QDateTime &time, double rate, bool preview)
{
    const auto block = std::ranges::find_if(m_blocks, [&](const Recording &b) { return time < b.end; });
    if (block == m_blocks.end())
        return;
    m_message.clear();
    m_position = time;
    m_blockEnd = block->end;
    m_preview = preview;
    m_rate = rate;
    m_anchor = {};
    m_sinceStart.start();
    const StreamSource stream = source();
    if (stream.url.isEmpty()) {
        stop();
        return;
    }
    m_view->player().setRate(rate);
    m_view->player().open(stream);
}

void RecordingTrack::stop()
{
    m_blockEnd = {};
    m_anchor = {};
    m_preview = false;
    m_view->setIdleText(m_message);
    m_view->player().close();
}

void RecordingTrack::finishBlock()
{
    if (!isOpen())
        return;
    m_doneUntil = m_blockEnd;
    stop();
    m_view->dropPicture();
}

bool RecordingTrack::isShowing() const
{
    return m_anchor.isValid() && m_view->player().state() == State::Playing;
}

void RecordingTrack::setAnchor()
{
    m_anchor = m_position;
    m_anchorStream = m_view->player().streamTime();
    m_sinceAnchor.start();
}

void RecordingTrack::setRate(double rate)
{
    if (rate == m_rate)
        return;
    m_rate = rate;
    m_view->player().setRate(rate);
    if (m_anchor.isValid())
        setAnchor();
}

void RecordingTrack::update(const QDateTime &clock)
{
    if (!isOpen() || m_preview)
        return;
    if (!isShowing()) {
        // Others may go on meanwhile. The next attempt starts where they are then.
        if (clock > m_position && m_view->player().state() == State::Reconnecting) {
            m_position = clock;
            if (m_position >= m_blockEnd)
                finishBlock();
            else
                m_view->player().setNextSource(source());
        }
        return;
    }
    const qint64 elapsed = m_sinceAnchor.elapsed();
    qint64 played = m_view->player().streamTime() - m_anchorStream;
    // Some devices send no usable time. Then it counts how long the stream has been running.
    const bool usable = m_anchorStream >= 0 && played >= 0 && played < elapsed * 10 + 5000
        && (elapsed < 3000 || played > elapsed / 20);
    if (!usable)
        played = elapsed;
    m_position = std::max(m_position, m_anchor.addMSecs(played));

    const bool slow = m_rate > 1 && elapsed > 5000
        && double(played) < double(elapsed) * (1 + (m_rate - 1) * 0.3);
    if (m_position >= m_blockEnd)
        finishBlock();
    if (slow)
        emit rateRejected();
}

void RecordingTrack::playerChanged()
{
    const VlcPlayer &player = m_view->player();
    if (player.state() == State::Playing) {
        m_loadingTime = m_sinceStart.elapsed();
        m_view->dropPicture();
        if (m_preview) {
            // The first picture has to reach the screen before it can be kept.
            QTimer::singleShot(400, this, [this] {
                if (m_preview && m_view->player().state() == State::Playing) {
                    m_view->holdPicture();
                    stop();
                }
            });
        } else {
            setAnchor();
        }
    } else if (player.state() == State::Failed && player.error() == VlcPlayer::Error::LoginRejected) {
        QMetaObject::invokeMethod(this, &RecordingTrack::loginRejected, Qt::QueuedConnection);
    } else if (player.state() == State::Reconnecting) {
        // Recorders just stop sending at the end, often a little early.
        const bool ended = m_anchor.isValid() && m_position.secsTo(m_blockEnd) <= 10;
        m_anchor = {};
        if (ended) // not from inside the player's own signal
            QMetaObject::invokeMethod(this, &RecordingTrack::finishBlock, Qt::QueuedConnection);
        else
            m_view->player().setNextSource(source()); // go on where it stopped
    }
    emit changed();
}
