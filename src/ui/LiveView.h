#pragma once

#include "player/VlcPlayer.h"

#include <QImage>
#include <QTimer>
#include <QWidget>

#include <memory>
#include <optional>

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
    // Instead of a stream: a single picture in full resolution.
    void showPicture(const QImage &picture);
    const QImage &heldPicture() const { return m_picture; }
    QRectF heldArea() const { return m_pictureArea; } // from 0 to 1 is the picture itself
    bool hasPicture() const; // a current or a held one

    // The picture can be enlarged on the screen, with the wheel and the Alt key. The camera
    // does not move. Dragging shows another part of it.
    struct Zoom
    {
        double factor = 1;
        QPointF center{0.5, 0.5}; // from 0 to 1 in both directions
    };
    static constexpr double maxZoom = 8;
    const Zoom &zoom() const { return m_zoom; }
    void setZoom(const Zoom &zoom);
    bool isZoomed() const { return m_zoom.factor > 1; }
    QString zoomText() const; // empty: not enlarged
    bool handleZoomKey(const QKeyEvent *event); // true: was one

    // What the views of one window are showing, as large as on the screen. Null: no picture.
    static QList<QImage> pictures(const QList<LiveView *> &views);

signals:
    void zoomChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    static QList<QImage> copyFromScreen(const QList<LiveView *> &playing);
    QRectF visibleArea() const;
    void zoomBy(double steps, const QPointF &fixedPoint);
    void applyZoom();

    QString m_idleText;
    QColor m_idleColor = Qt::black;
    QLabel *m_banner;
    QImage m_picture;
    QRectF m_pictureArea; // what the held picture shows, like visibleArea()
    QSizeF m_pictureSize; // only its proportions matter
    Zoom m_zoom;
    std::optional<QPointF> m_dragged; // last position of the mouse
    QTimer m_bannerTimer;
    std::unique_ptr<VlcPlayer> m_player;
};
