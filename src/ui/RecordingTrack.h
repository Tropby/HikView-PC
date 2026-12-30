#pragma once

#include "core/Recording.h"
#include "player/FrameReader.h"
#include "ui/GridView.h"

#include <QElapsedTimer>
#include <QObject>

class LiveView;

// The recordings of one camera, shown in one view. When to play what is decided by the
// PlaybackGroup.
class RecordingTrack : public QObject
{
    Q_OBJECT

public:
    RecordingTrack(LiveView *view, GridView::AccessLookup lookup, QObject *parent);
    // Has to go before its view does.
    ~RecordingTrack() override;

    LiveView *view() const { return m_view; }
    const std::optional<Camera> &camera() const { return m_camera; }
    // Stops and forgets the recordings.
    void setCamera(const std::optional<Camera> &camera);
    void setRecordings(const QList<Recording> &recordings);
    const QList<Recording> &recordings() const { return m_recordings; }
    // Shown as long as nothing is played.
    void setMessage(const QString &text);

    // The first moment from the given one on that can be played. Invalid: there is none.
    QDateTime playableFrom(const QDateTime &time) const;
    bool covers(const QDateTime &time) const { return playableFrom(time) == time; }

    // A preview stops by itself after the first picture and keeps it.
    void start(const QDateTime &time, double rate, bool preview);
    void stop();
    // What has already been played to its end may be played again.
    void rewind() { m_doneUntil = {}; }

    // Shows the picture after or before the one that is held, in full resolution. The pictures
    // around it are read first if necessary.
    void step(int direction);
    void forgetFrames(); // they need much memory

    bool isOpen() const { return m_blockEnd.isValid(); }
    bool isShowing() const;
    // The moment on the screen, as of the last update().
    QDateTime position() const { return m_position; }
    void update(const QDateTime &clock);
    qint64 sinceStart() const { return m_sinceStart.elapsed(); }
    qint64 loadingTime() const { return m_loadingTime; } // ms until the first picture; 0: unknown

signals:
    void changed();      // connection state
    void rateRejected(); // the recorder only plays at normal speed
    void loginRejected();
    void stepped(); // position() has changed

private:
    void playerChanged();
    void setAnchor();
    void finishBlock();
    StreamSource source();
    void readFrames(int direction, int secondsBefore);
    void framesRead(FrameReader::Error error, int direction, int secondsBefore);
    void showFrame(int index);

    LiveView *m_view;
    GridView::AccessLookup m_lookup;
    std::optional<Camera> m_camera;
    QList<Recording> m_recordings;
    QList<Recording> m_blocks; // what can be played in one go
    QString m_message;
    QDateTime m_position;
    QDateTime m_blockEnd; // of what is open
    QDateTime m_doneUntil;
    bool m_preview = false;
    double m_rate = 1;
    QElapsedTimer m_sinceStart;
    qint64 m_loadingTime = 0;

    FrameReader *m_reader = nullptr;
    FrameReader::Frames m_frames;
    int m_frame = -1; // the one on the screen
    double m_frameRate = 25;

    // The position is the anchor plus what has been played since.
    QDateTime m_anchor; // invalid: no picture yet
    qint64 m_anchorStream = 0;
    QElapsedTimer m_sinceAnchor;
};
