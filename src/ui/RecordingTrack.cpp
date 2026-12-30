#include "ui/RecordingTrack.h"

#include "ui/LiveView.h"

#include <QTimer>

#include <algorithm>
#include <utility>

using State = VlcPlayer::State;

RecordingTrack::RecordingTrack(LiveView *view, GridView::AccessLookup lookup, QObject *parent)
    : QObject(parent), m_view(view), m_lookup(std::move(lookup))
{
    connect(&m_view->player(), &VlcPlayer::stateChanged, this, &RecordingTrack::playerChanged);
    connect(&m_view->player(), &VlcPlayer::speedRefused, this, &RecordingTrack::rateRejected,
            Qt::QueuedConnection);
}

RecordingTrack::~RecordingTrack()
{
    forgetFrames();
    m_view->player().disconnect(this);
    m_view->player().close();
}

void RecordingTrack::setCamera(const std::optional<Camera> &camera)
{
    stop();
    forgetFrames();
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

StreamSource RecordingTrack::source()
{
    const auto access = m_camera ? m_lookup(m_camera->device) : std::nullopt;
    if (!access)
        return {};
    StreamSource source =
        Recordings::source(access->device, m_camera->channel, access->credentials, m_position,
                           m_blockEnd, m_recordings.isEmpty() ? QString() : m_recordings.first().uri);
    source.speed = m_preview ? 1 : m_rate;
    return source;
}

void RecordingTrack::start(const QDateTime &time, double rate, bool preview)
{
    const auto block = std::ranges::find_if(m_blocks, [&](const Recording &b) { return time < b.end; });
    if (block == m_blocks.end())
        return;
    forgetFrames();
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

void RecordingTrack::forgetFrames()
{
    delete std::exchange(m_reader, nullptr);
    m_frames = {};
    m_frame = -1;
}

void RecordingTrack::step(int direction)
{
    if (isOpen() || m_reader || m_view->heldPicture().isNull())
        return;
    const int wanted = m_frame + direction;
    if (m_frame >= 0 && wanted >= 0 && wanted < int(m_frames.size()))
        showFrame(wanted);
    else
        readFrames(direction, direction > 0 ? 1 : 3);
}

void RecordingTrack::readFrames(int direction, int secondsBefore)
{
    const auto access = m_camera ? m_lookup(m_camera->device) : std::nullopt;
    const auto block = std::ranges::find_if(m_blocks, [this](const Recording &b) {
        return b.start <= m_position && m_position < b.end;
    });
    if (!access || block == m_blocks.end())
        return;
    QDateTime from = m_position.addSecs(-secondsBefore);
    from = std::max(block->start, from.addMSecs(-from.time().msec())); // recorders know full seconds
    StreamSource source = Recordings::source(
        access->device, m_camera->channel, access->credentials, from,
        std::min(block->end, m_position.addSecs(6)), m_recordings.first().uri);
    source.speed = 4; // only to have the pictures sooner
    m_view->showBanner(tr("Lädt Einzelbilder …"));
    m_reader = new FrameReader(source,
                               FrameReader::Sample::of(m_view->heldPicture(), m_view->heldArea()),
                               double(from.msecsTo(m_position)) / 1000, direction < 0, this);
    connect(m_reader, &FrameReader::finished, this, [=, this](FrameReader::Error error) {
        framesRead(error, direction, secondsBefore);
    });
    m_reader->start();
}

void RecordingTrack::framesRead(FrameReader::Error error, int direction, int secondsBefore)
{
    FrameReader *reader = std::exchange(m_reader, nullptr);
    reader->deleteLater();
    m_view->hideBanner();
    if (error == FrameReader::Error::LoginRejected) {
        emit loginRejected();
        return;
    }
    if (error != FrameReader::Error::None) {
        m_view->showBanner(tr("Die Einzelbilder konnten nicht geladen werden"));
        return;
    }
    // Recorders begin with a complete picture, which may be later than wanted.
    if (reader->isKnownFirst() && secondsBefore < 7)
        return readFrames(direction, secondsBefore + 4);
    m_frames = reader->frames();
    m_frame = reader->known();
    m_frameRate = reader->frameRate();
    const int wanted = m_frame + direction;
    if (wanted >= 0 && wanted < int(m_frames.size()))
        showFrame(wanted);
    else
        m_view->showBanner(direction > 0 ? tr("Hier endet die Aufnahme")
                                         : tr("Hier beginnt die Aufnahme"));
}

void RecordingTrack::showFrame(int index)
{
    m_position = m_position.addMSecs(qRound((index - m_frame) * 1000 / m_frameRate));
    m_frame = index;
    m_view->showPicture(m_frames.at(size_t(index))->image());
    emit stepped();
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
        && ((m_rate == 1 && elapsed < 500) || played > elapsed / 20);
    if (!usable)
        played = elapsed;
    m_position = std::max(m_position, m_anchor.addMSecs(qint64(double(played) * m_rate)));

    if (m_position >= m_blockEnd)
        finishBlock();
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
