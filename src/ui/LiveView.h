#pragma once

#include "player/VlcPlayer.h"

#include <QImage>
#include <QTimer>
#include <QWidget>

#include <memory>

class QLabel;

// Black video area. Shows the connection state as text while there is no picture.
class LiveView : public QWidget
{
    Q_OBJECT

public:
    explicit LiveView(QWidget *parent = nullptr);
    ~LiveView() override;

    VlcPlayer &player() { return *m_player; }
    QString statusText() const;
    // Shown while no stream is open.
    void setIdleText(const QString &text);
    // Colour of the area while no stream is open.
    void setIdleColor(const QColor &color);
    // Shows a text on top of the video for a few seconds.
    void showBanner(const QString &text);
    void hideBanner();
    // Keeps the current picture while the stream is closed or opened again.
    void holdPicture() { holdPictures({this}); }
    static void holdPictures(const QList<LiveView *> &views); // of one window, all at once
    void dropPicture();
    bool hasPicture() const; // a current or a held one
    // What the views of one window are showing, as large as on the screen. Null: no picture.
    static QList<QImage> pictures(const QList<LiveView *> &views);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    static QList<QImage> copyFromScreen(const QList<LiveView *> &playing);

    QString m_idleText;
    QColor m_idleColor = Qt::black;
    QLabel *m_banner;
    QImage m_picture;
    QTimer m_bannerTimer;
    std::unique_ptr<VlcPlayer> m_player;
};
