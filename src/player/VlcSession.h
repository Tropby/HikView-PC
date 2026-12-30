#pragma once

#include "core/StreamSource.h"

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QWidget>

#include <atomic>

struct libvlc_instance_t;
struct libvlc_media_player_t;
struct libvlc_event_t;

// One single connection attempt: own libVLC instance, own media player, own native window.
//
// Nothing is reused between attempts, so a player that is still shutting down can never
// draw into the window of its successor. The separate instance also makes it possible to
// tell which stream a login request belongs to; libVLC reports those per instance.
class VlcSession : public QObject
{
    Q_OBJECT

public:
    VlcSession(const StreamSource &source, bool muted, QWidget *host);
    ~VlcSession() override;

    bool start();
    // Ends the session. Stopping may block on the network, so it runs on another thread;
    // the object deletes itself afterwards. No signals are emitted after this call.
    void retire();

    void setMuted(bool muted);
    void showVideo();
    // Part of the picture to show, from 0 to 1 in both directions. Empty: all of it.
    void setSection(const QRectF &section);
    // As it is meant to be seen, even if its pixels are not square. Empty: not known yet.
    QSizeF pictureSize() const;
    bool isOpened() const { return m_opened; }
    int decodedPictures() const;
    qint64 streamTime() const;

signals:
    void loginRequested();
    void failed();
    void ended();
    void speedRefused();

private:
    static void onVlcEvent(const libvlc_event_t *event, void *self);
    void installLoginHandler();
    void post(void (VlcSession::*signal)());
    struct Pixels
    {
        QSize count;
        double shape = 1; // width of one compared to its height
    };
    Pixels pixels() const;

    StreamSource m_source;
    bool m_muted;
    QByteArray m_crop; // as libVLC knows it
    QPointer<QWidget> m_surface;
    libvlc_instance_t *m_vlc = nullptr;
    libvlc_media_player_t *m_player = nullptr;
    std::atomic_bool m_opened = false;
    std::atomic_bool m_retired = false;
};
