#include "ui/PlaybackGroup.h"

#include "ui/LiveView.h"

#include <algorithm>

PlaybackGroup::PlaybackGroup(const QList<LiveView *> &views, const GridView::AccessLookup &lookup,
                             QObject *parent)
    : QObject(parent), m_wantsPreview(views.size(), false)
{
    for (LiveView *view : views) {
        auto *track = new RecordingTrack(view, lookup, this);
        m_tracks.append(track);
        connect(track, &RecordingTrack::changed, this, &PlaybackGroup::stateChanged);
        connect(track, &RecordingTrack::stepped, this, [this, track] {
            m_clock = track->position();
            emit positionChanged();
        });
        connect(track, &RecordingTrack::rateRejected, this, [this] {
            if (m_rate == 1)
                return; // another one was first
            setRate(1);
            emit rateRejected();
        });
        connect(track, &RecordingTrack::loginRejected, this, [this, track] {
            if (!track->camera())
                return;
            const Device device = track->camera()->device;
            m_verified.removeIf([&](const Device &d) { return d.isSameAs(device); });
            for (RecordingTrack *other : std::as_const(m_tracks)) {
                if (other->camera() && other->camera()->device.isSameAs(device)) {
                    other->stop();
                    other->setRecordings({}); // keeps the others from trying it as well
                    other->setMessage(tr("Anmeldung abgelehnt. Bitte Benutzer und Passwort prüfen."));
                }
            }
            if (blocks().isEmpty())
                m_playing = false;
            emit loginRejected(device);
            emit stateChanged();
        });
    }
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &PlaybackGroup::tick);
}

QList<Recording> PlaybackGroup::blocks() const
{
    QList<Recording> all;
    for (const RecordingTrack *track : m_tracks)
        all += track->recordings();
    std::ranges::stable_sort(all, {}, &Recording::start);
    return Recordings::joined(all);
}

QDateTime PlaybackGroup::nextRecording(const QDateTime &time) const
{
    QDateTime next;
    for (const RecordingTrack *track : m_tracks) {
        const QDateTime candidate = track->playableFrom(time);
        if (candidate.isValid() && (!next.isValid() || candidate < next))
            next = candidate;
    }
    return next;
}

void PlaybackGroup::stopAll()
{
    QList<LiveView *> views;
    for (const RecordingTrack *track : std::as_const(m_tracks)) {
        if (track->isOpen())
            views.append(track->view());
    }
    LiveView::holdPictures(views);
    for (RecordingTrack *track : std::as_const(m_tracks)) {
        if (track->isOpen())
            track->stop();
    }
}

void PlaybackGroup::play()
{
    if (m_playing || !m_clock.isValid())
        return;
    m_playing = true;
    emit stateChanged();
    seek(m_clock);
}

void PlaybackGroup::step(int direction)
{
    if (m_playing)
        pause();
    if (!m_wantsPreview.at(m_leader))
        m_tracks.at(m_leader)->step(direction);
}

void PlaybackGroup::pause()
{
    for (RecordingTrack *track : std::as_const(m_tracks))
        track->forgetFrames();
    m_wantsPreview.fill(false);
    m_timer.stop();
    stopAll();
    for (RecordingTrack *track : std::as_const(m_tracks)) {
        if (!track->recordings().isEmpty() && track->covers(m_clock))
            track->setMessage({});
    }
    if (std::exchange(m_playing, false))
        emit stateChanged();
}

void PlaybackGroup::seek(const QDateTime &time)
{
    for (RecordingTrack *track : std::as_const(m_tracks))
        track->rewind();
    const QDateTime next = nextRecording(time);
    if (!next.isValid()) {
        if (m_playing) {
            pause();
            emit finished();
        }
        return;
    }
    m_clock = next;
    stopAll();
    for (int i = 0; i < count(); ++i) {
        const bool covers = m_tracks[i]->covers(m_clock);
        m_wantsPreview[i] = !m_playing && covers;
        if (covers)
            m_tracks[i]->setMessage(tr("Lädt …"));
    }
    m_sinceSeek.start(); // several jumps in a row open the streams only once
    m_timer.start();
    emit positionChanged();
}

void PlaybackGroup::setRate(double rate)
{
    if (rate == m_rate)
        return;
    m_rate = rate;
    if (m_playing)
        seek(m_clock); // the recorder is asked for the speed at the beginning
    emit stateChanged();
}

void PlaybackGroup::tick()
{
    for (RecordingTrack *track : std::as_const(m_tracks)) {
        track->update(m_clock);
        if (track->isShowing()) {
            const Device &device = track->camera()->device;
            if (std::ranges::none_of(m_verified, [&](const Device &d) { return d.isSameAs(device); }))
                m_verified.append(device);
        }
    }
    if (m_playing)
        advanceClock();
    if (m_sinceSeek.elapsed() >= 250)
        openNext();

    for (int i = 0; i < count(); ++i) {
        RecordingTrack *track = m_tracks[i];
        if (track->isOpen() || track->recordings().isEmpty())
            continue;
        if (!track->covers(m_clock)) {
            track->setMessage(tr("Keine Aufnahme zu dieser Zeit"));
            track->view()->dropPicture();
        } else {
            track->setMessage(m_playing || m_wantsPreview[i] ? tr("Lädt …") : QString());
        }
    }
    const bool previewing = m_wantsPreview.contains(true)
        || std::ranges::any_of(m_tracks, [](const RecordingTrack *t) { return t->isOpen(); });
    if (!m_playing && !previewing)
        m_timer.stop();
}

void PlaybackGroup::advanceClock()
{
    const RecordingTrack *leader = m_tracks[m_leader]->isShowing() ? m_tracks[m_leader] : nullptr;
    bool open = false;
    for (const RecordingTrack *track : std::as_const(m_tracks)) {
        open = open || track->isOpen();
        if (!leader && track->isShowing())
            leader = track;
    }
    if (leader) {
        if (leader->position() > m_clock) {
            m_clock = leader->position();
            emit positionChanged();
        }
    } else if (!open) {
        // Without a stream time only passes by jumping to the next recording.
        const QDateTime next = nextRecording(m_clock);
        if (!next.isValid()) {
            pause();
            emit finished();
        } else if (next > m_clock) {
            m_clock = next;
            emit positionChanged();
        }
    }
    // One that fell behind, for example after a bad connection, joins the others again.
    for (RecordingTrack *track : std::as_const(m_tracks)) {
        if (track != leader && track->isShowing() && track->sinceStart() > 15'000
            && track->position().msecsTo(m_clock) > 4000 * m_rate)
            track->stop();
    }
}

// While others are playing, time goes on until the first picture arrives.
QDateTime PlaybackGroup::joiningTime(const RecordingTrack &track) const
{
    if (std::ranges::none_of(m_tracks, [](const RecordingTrack *t) { return t->isShowing(); }))
        return m_clock;
    // A long loading time was an exception, for example a new attempt after a failure.
    const qint64 loading = track.loadingTime() > 0 ? std::min<qint64>(track.loadingTime(), 3000) : 1000;
    const QDateTime time = m_clock.addMSecs(qint64(double(loading) * m_rate));
    return track.covers(time) ? time : m_clock;
}

// One stream at a time, which keeps window and recorder responsive.
void PlaybackGroup::openNext()
{
    for (int i = 0; i < count(); ++i) {
        RecordingTrack *track = m_tracks[i];
        if (track->isOpen() || !track->camera() || !(m_playing || m_wantsPreview[i])
            || !track->covers(m_clock))
            continue;
        // As long as it is not known whether the login works only one stream may try it.
        const Device &device = track->camera()->device;
        const bool verified =
            std::ranges::any_of(m_verified, [&](const Device &d) { return d.isSameAs(device); });
        const bool trying = std::ranges::any_of(m_tracks, [&](const RecordingTrack *other) {
            return other->isOpen() && other->camera()->device.isSameAs(device);
        });
        if (!verified && trying)
            continue;
        track->start(m_playing ? joiningTime(*track) : m_clock, m_rate, m_wantsPreview[i]);
        m_wantsPreview[i] = false;
        return;
    }
}
