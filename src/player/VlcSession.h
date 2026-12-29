#pragma once

#include "core/StreamSource.h"

#include <QObject>
#include <QPointer>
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
    bool isOpened() const { return m_opened; }
    int decodedPictures() const;
    void setRate(double rate);
    qint64 streamTime() const;

signals:
    void loginRequested();
    void failed();
    void ended();

private:
    static void onVlcEvent(const libvlc_event_t *event, void *self);
    void installLoginHandler();
    void post(void (VlcSession::*signal)());

    StreamSource m_source;
    bool m_muted;
    QPointer<QWidget> m_surface;
    libvlc_instance_t *m_vlc = nullptr;
    libvlc_media_player_t *m_player = nullptr;
    std::atomic_bool m_opened = false;
    std::atomic_bool m_retired = false;
};
