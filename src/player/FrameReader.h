#pragma once

#include "core/StreamSource.h"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QRectF>
#include <QTimer>

#include <memory>
#include <vector>

struct libvlc_instance_t;
struct libvlc_media_player_t;
struct libvlc_event_t;
class SpeedRelay;

// Reads single pictures of a recording into memory, around one that is known already.
//
// libVLC can only step forwards, and only through the second it has buffered. Recorders start at
// full seconds or wherever they like. So a short piece is read, and the known picture is looked
// for in it by comparing. After that every step in both directions is exact.
class FrameReader : public QObject
{
    Q_OBJECT

public:
    enum class Error { None, EngineFailed, LoginRejected, NoData };
    Q_ENUM(Error)

    // A full picture as decoded. Takes less than half the memory of an image.
    struct Frame
    {
        QSize size;
        int pitch = 0;
        int lines = 0;
        std::vector<uchar> data; // Y, then U and V in half the size each way
        QImage image() const;
    };
    using Frames = std::vector<std::shared_ptr<const Frame>>;

    // Brightness of a picture, or of a part of it, in few places.
    struct Sample
    {
        QRectF section; // of the whole picture, from 0 to 1
        QByteArray values;
        // The area is what the image shows. It may go beyond the picture, where there are bars.
        static Sample of(const QImage &image, const QRectF &area);
        double difference(const Frame &frame) const;
    };

    // The known picture is expected that many seconds after the beginning.
    FrameReader(const StreamSource &source, const Sample &known, double expected, bool backwards,
                QObject *parent = nullptr);
    ~FrameReader() override;

    void start();

    // Valid once finished
    const Frames &frames() const { return m_frames; }
    int known() const { return m_known; }       // index of the known picture
    bool isKnownFirst() const { return m_first; } // of all that were read; it may be the wrong one
    double frameRate() const { return m_frameRate; }

signals:
    void finished(FrameReader::Error error);

private:
    struct Store;
    static void onVlcEvent(const libvlc_event_t *event, void *self);
    void installCallbacks();
    void supervise();
    void stop(Error error);

    StreamSource m_source;
    std::shared_ptr<Store> m_store; // shared with the threads of libVLC
    Frames m_frames;
    int m_known = -1;
    bool m_first = false;
    double m_frameRate = 25;
    SpeedRelay *m_relay = nullptr;
    libvlc_instance_t *m_vlc = nullptr;
    libvlc_media_player_t *m_player = nullptr;
    QTimer m_timer;
    QElapsedTimer m_sinceProgress;
    size_t m_count = 0;
    bool m_stopped = false;
};
