#pragma once

#include "ui/RecordingTrack.h"

#include <QTimer>

// Plays the recordings of several cameras side by side. All of them follow one clock, which
// skips the times at which none of them has a recording.
//
// Pausing closes the streams and keeps the pictures. Recorders allow only few playbacks at a
// time and drop paused ones after a while anyway.
class PlaybackGroup : public QObject
{
    Q_OBJECT

public:
    PlaybackGroup(const QList<LiveView *> &views, const GridView::AccessLookup &lookup,
                  QObject *parent = nullptr);

    RecordingTrack &track(int index) const { return *m_tracks.at(index); }
    int count() const { return int(m_tracks.size()); }
    // The clock follows this one, so that its time is exact.
    void setLeader(int index) { m_leader = index; }
    // Of all cameras together.
    QList<Recording> blocks() const;

    void play();
    void pause();
    // Goes to this moment, or to the next recording after it. While paused it only fetches the
    // pictures.
    void seek(const QDateTime &time);
    // Pauses and goes one picture forwards or backwards. Only the leader does.
    void step(int direction);
    void setRate(double rate);

    bool isPlaying() const { return m_playing; }
    double rate() const { return m_rate; }
    QDateTime position() const { return m_clock; }

signals:
    void positionChanged();
    void stateChanged(); // playing or not, or a connection
    void rateRejected();
    void finished();     // no more recordings
    void loginRejected(const Device &device);

private:
    void tick();
    void advanceClock();
    void openNext();
    QDateTime joiningTime(const RecordingTrack &track) const;
    void stopAll();
    QDateTime nextRecording(const QDateTime &time) const;

    QList<RecordingTrack *> m_tracks;
    int m_leader = 0;
    QDateTime m_clock;
    bool m_playing = false;
    double m_rate = 1;
    QList<bool> m_wantsPreview;
    QList<Device> m_verified; // devices whose login worked
    QElapsedTimer m_sinceSeek;
    QTimer m_timer;
};
