#pragma once

#include "core/Recording.h"
#include "ui/GridView.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class LiveView;

// Plays the recordings of one camera in a view and knows which moment it shows.
//
// Pausing closes the stream and keeps the picture. Recorders allow only few playbacks at a
// time and drop paused ones after a while anyway.
class RecordingPlayer : public QObject
{
    Q_OBJECT

public:
    RecordingPlayer(LiveView *view, GridView::AccessLookup lookup, QObject *parent = nullptr);

    // Stops. The recordings have to be sorted.
    void setCamera(const std::optional<Camera> &camera);
    void setRecordings(const QList<Recording> &recordings);
    const QList<Recording> &recordings() const { return m_recordings; }

    void play();
    void pause();
    // Goes to this moment, or to the next recording after it. While paused it only fetches the
    // picture.
    void seek(const QDateTime &time);
    void setRate(double rate);

    bool isPlaying() const { return m_playing; }
    double rate() const { return m_rate; }
    QDateTime position() const { return m_position; }

signals:
    void positionChanged();
    void stateChanged(); // playing or not, or the connection
    void rateRejected(); // the recorder only delivers normal speed
    void finished();     // no more recordings
    void loginRejected(const Device &device);

private:
    void open();
    void close();
    void tick();
    void applyRate(double rate);
    void endPreview();
    void playerChanged();
    void advance(); // to what follows the current recording
    void setAnchor();
    StreamSource source() const;

    LiveView *m_view;
    GridView::AccessLookup m_lookup;
    std::optional<Camera> m_camera;
    QList<Recording> m_recordings;
    QList<Recording> m_blocks; // what can be played in one go
    QDateTime m_position;
    bool m_playing = false;
    bool m_preview = false; // paused, but waiting for the picture of a new position
    double m_rate = 1;

    // The position is the anchor plus what has been played since.
    QDateTime m_anchor;
    qint64 m_anchorStream = 0;
    QElapsedTimer m_sinceAnchor;
    QDateTime m_blockEnd;

    QTimer m_openTimer; // several jumps in a row open only one stream
    QTimer m_tickTimer;
};
