#pragma once

#include "core/Scene.h"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class LiveView;

// The video grid. Every tile plays the camera that was assigned to it.
class GridView : public QWidget
{
    Q_OBJECT

public:
    // Current address, login and channel names of a device. No value: device or login unknown.
    struct Access
    {
        Device device;
        Credentials credentials;
        QList<Channel> channels;
    };
    using AccessLookup = std::function<std::optional<Access>(const Device &)>;

    explicit GridView(AccessLookup lookup, QWidget *parent = nullptr);
    ~GridView() override;

    // The streams of the background contents stay connected, so that they can be shown at once.
    // The ones needed next come first.
    void setContent(const GridContent &content, const QList<GridContent> &background = {});
    void setBackground(const QList<GridContent> &background);
    // Closes all streams until it is switched off again.
    void setSuspended(bool on);
    GridContent content() const;
    void setLayout(GridLayout layout);
    GridLayout layoutKind() const { return m_layout; }
    // Whether the user can move and remove cameras with mouse and keyboard.
    void setEditable(bool on);

    struct StreamCount
    {
        int visible = 0;    // with a picture
        int background = 0; // with a picture, but not visible
        int pending = 0;    // still without a picture
    };
    StreamCount streamCount() const;
    // Devices of all streams, also of those in the background.
    struct UsedDevice
    {
        Device device;
        bool playing = false; // so its login works
    };
    QList<UsedDevice> usedDevices() const;
    // Tells whether a camera sees motion; updateMotion() has to be called when that changes.
    void setMotionLookup(std::function<bool(const Camera &)> lookup) { m_isMoving = std::move(lookup); }
    void updateMotion() { update(); }

    int selected() const { return m_selected; }
    void select(int tile);
    std::optional<Camera> selectedCamera() const;
    std::optional<Camera> shownCamera(int tile) const { return m_tiles.at(tile).shown; }
    LiveView *view(int tile) const;

    // While a tile is enlarged this only changes what it shows, not the saved assignment.
    void setCamera(int tile, const std::optional<Camera> &camera);
    void swapCameras(int a, int b);
    // Fills the tiles from the first one on; surplus cameras are left out.
    void fill(const QList<Camera> &cameras);

    void setEnlarged(bool on);
    bool isEnlarged() const { return m_enlarged; }
    bool isZoomed() const; // the picture of any tile

    // Tiles use the sub stream when they are small. This reverses it for the selected tile.
    void setSubStream(bool on);
    bool usesSubStream() const;
    QString qualityText(int tile) const; // "LQ" or "HQ"
    void setSound(bool on);
    // Dark surroundings for full screen.
    void setDark(bool on);
    void reconnect();

    // Address, login or channel names of the device have changed.
    void refreshDevice(const Device &device);
    // Both devices are the same one; refreshDevice() has to follow.
    void replaceDevice(const Device &before, const Device &now);
    void removeDevice(const Device &device);

    static QString cameraMimeType();
    static QString tileMimeType();

signals:
    void contentChanged();   // assignment or layout, worth saving
    void selectionChanged(); // selected tile or what it shows
    void activated();        // double click or Enter on the selected tile
    void menuRequested(const QPoint &globalPosition);
    void loginRejected(const Device &device);
    void selectedStateChanged(); // connection state of the selected tile
    void streamsChanged();       // streamCount() may be different now

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    // A connection to a camera. It belongs to a tile or runs in the background.
    struct Stream
    {
        LiveView *view = nullptr;
        std::optional<Camera> camera;
        bool subStream = false;
        bool queued = false;  // about to be opened
        bool waiting = false; // until another stream has proven that the login works

        bool plays(const Camera &wanted, bool wantedSubStream) const;
    };
    struct Tile
    {
        Stream *stream = nullptr;
        std::optional<Camera> assigned;
        std::optional<Camera> shown; // differs from assigned only while enlarged
        bool reverseQuality = false;
        QRect area;
    };

    bool wantsSubStream(int tile) const;
    int tileAt(const QPoint &position) const;
    void arrange();
    void sync(const QList<int> &tiles);
    void syncAll();
    void updateBackground();
    void showTitle(int tile);
    Camera withCurrentAddress(const Camera &camera) const;
    int tileOf(const Stream *stream) const;
    bool isAttached(const Stream *stream) const;
    Stream *freeStream();
    void start(Stream &stream, const Camera &camera, bool subStream);
    void stop(Stream &stream);
    void restart(Stream &stream);
    void openNext();
    void playerChanged(Stream &stream);
    bool isProbing(const Device &device) const;
    void releaseWaiting(const Device &device);
    void updateSound();
    void updateIdleColor(Tile &tile);

    AccessLookup m_lookup;
    std::function<bool(const Camera &)> m_isMoving;
    std::vector<std::unique_ptr<Stream>> m_streams;
    QList<Tile> m_tiles;
    QList<GridContent> m_background;
    QElapsedTimer m_sinceSync;
    GridLayout m_layout = GridLayout::Four;
    int m_selected = 0;
    bool m_enlarged = false;
    bool m_editable = true;
    bool m_suspended = false;
    bool m_sound = false;
    bool m_dark = false;
    QList<Device> m_verified; // devices whose login worked
    QTimer m_openTimer;
    QPoint m_pressPosition;
    int m_pressTile = -1;
};
