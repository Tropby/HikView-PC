#pragma once

#include "core/Camera.h"
#include "core/GridLayout.h"

#include <QList>
#include <QWidget>

#include <optional>

class LiveView;

// The tiles of the playback mode. Only looks after their arrangement and the mouse.
class PlaybackGrid : public QWidget
{
    Q_OBJECT

public:
    // Recorders can hardly play more at the same time.
    static constexpr int maxTiles = 9;

    explicit PlaybackGrid(QWidget *parent = nullptr);

    LiveView *view(int tile) const { return m_views.at(tile); }
    QList<LiveView *> views() const { return m_views; }
    void setCamera(int tile, const std::optional<Camera> &camera);
    const std::optional<Camera> &camera(int tile) const { return m_cameras.at(tile); }

    void setLayout(GridLayout layout);
    GridLayout layoutKind() const { return m_layout; }
    int count() const { return tileCount(m_layout); } // visible tiles
    void select(int tile);
    int selected() const { return m_selected; }
    void setEnlarged(bool on);
    bool isEnlarged() const { return m_enlarged; }

signals:
    void selectionChanged();
    void activated(); // double click on the selected tile
    void cameraDropped(int tile, const Camera &camera);
    void tileDropped(int from, int to);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void arrange();
    int tileAt(const QPoint &position) const;

    QList<LiveView *> m_views;
    QList<std::optional<Camera>> m_cameras;
    QList<QRect> m_areas; // empty: not visible
    GridLayout m_layout = GridLayout::Single;
    int m_selected = 0;
    bool m_enlarged = false;
    int m_pressTile = -1;
    QPoint m_pressPosition;
};
