#include "ui/GridView.h"

#include "storage/Json.h"
#include "ui/LiveView.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QJsonDocument>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <numeric>

using State = VlcPlayer::State;
using Error = VlcPlayer::Error;

namespace {

constexpr int gap = 4;        // around every tile
constexpr int frame = 2;      // line around the selected tile
constexpr int bottomEdge = 6; // room for the rounded corners below the video
// Upper limit of open connections, visible or not. Every one costs about 55 MB and bandwidth.
constexpr int maxStreams = 32;

bool isSameAddress(const Device &a, const Device &b)
{
    return a.host == b.host && a.rtspPort == b.rtspPort;
}

bool isSmallTile(GridLayout layout, int tile)
{
    return tileCount(layout) > 1 && !(layout == GridLayout::OnePlusSeven && tile == 0);
}

} // namespace

QString GridView::cameraMimeType() { return QStringLiteral("application/x-hikview-camera"); }
QString GridView::tileMimeType() { return QStringLiteral("application/x-hikview-tile"); }

GridView::GridView(AccessLookup lookup, QWidget *parent)
    : QWidget(parent), m_lookup(std::move(lookup)), m_tiles(maxTiles)
{
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    setMinimumSize(480, 270);
    // Opening one stream after the other keeps the window and the devices responsive.
    m_openTimer.setInterval(120);
    connect(&m_openTimer, &QTimer::timeout, this, &GridView::openNext);
    for (Tile &tile : m_tiles)
        tile.stream = freeStream();
    syncAll();
}

GridView::~GridView()
{
    // Stop all of them first: each view waits for its own player when it is destroyed.
    for (const auto &stream : m_streams) {
        stream->view->player().disconnect(this);
        stream->view->player().close();
    }
}

void GridView::setContent(const GridContent &content, const QList<GridContent> &background)
{
    m_background = background;
    m_layout = content.layout;
    m_enlarged = false;
    m_selected = std::min(m_selected, tileCount(m_layout) - 1);
    for (int i = 0; i < maxTiles; ++i) {
        m_tiles[i].assigned = content.cameras.value(i);
        m_tiles[i].shown = m_tiles[i].assigned;
        m_tiles[i].reverseQuality = false;
    }
    syncAll();
    emit selectionChanged();
}

void GridView::setBackground(const QList<GridContent> &background)
{
    m_background = background;
    updateBackground();
}

void GridView::setSuspended(bool on)
{
    if (on == m_suspended)
        return;
    m_suspended = on;
    syncAll();
}

GridContent GridView::content() const
{
    GridContent content;
    content.layout = m_layout;
    for (int i = 0; i < maxTiles; ++i)
        content.cameras[i] = m_tiles[i].assigned;
    return content;
}

void GridView::setLayout(GridLayout layout)
{
    if (m_enlarged)
        setEnlarged(false);
    if (layout == m_layout)
        return;
    m_layout = layout;
    m_selected = std::min(m_selected, tileCount(layout) - 1);
    syncAll();
    emit contentChanged();
    emit selectionChanged();
}

LiveView *GridView::view(int tile) const { return m_tiles.at(tile).stream->view; }

std::optional<Camera> GridView::selectedCamera() const { return m_tiles.at(m_selected).shown; }

void GridView::select(int tile)
{
    if (tile < 0 || tile >= tileCount(m_layout) || tile == m_selected || m_enlarged)
        return;
    m_selected = tile;
    updateSound();
    update();
    emit selectionChanged();
}

void GridView::setCamera(int index, const std::optional<Camera> &camera)
{
    Tile &tile = m_tiles[index];
    tile.shown = camera;
    tile.reverseQuality = false;
    if (!m_enlarged)
        tile.assigned = camera;
    sync({index});
    // The caption may be out of sight or belong to a different picture for a moment.
    if (camera && index == m_selected)
        showTitle(index);
    if (!m_enlarged)
        emit contentChanged();
    if (index == m_selected)
        emit selectionChanged();
}

void GridView::swapCameras(int a, int b)
{
    if (a == b || m_enlarged)
        return;
    std::swap(m_tiles[a].assigned, m_tiles[b].assigned);
    for (const int index : {a, b}) {
        m_tiles[index].shown = m_tiles[index].assigned;
        m_tiles[index].reverseQuality = false;
    }
    sync({a, b});
    emit contentChanged();
    emit selectionChanged();
}

void GridView::fill(const QList<Camera> &cameras)
{
    if (m_enlarged)
        setEnlarged(false);
    for (int i = 0; i < std::min(tileCount(m_layout), int(cameras.size())); ++i) {
        Tile &tile = m_tiles[i];
        tile.assigned = tile.shown = cameras.at(i);
        tile.reverseQuality = false;
    }
    syncAll();
    emit contentChanged();
    emit selectionChanged();
}

void GridView::setEnlarged(bool on)
{
    if (on == m_enlarged || (on && tileCount(m_layout) == 1))
        return;
    m_enlarged = on;
    Tile &tile = m_tiles[m_selected];
    tile.reverseQuality = false;
    if (!on)
        tile.shown = tile.assigned;
    // All pictures of the grid keep playing in the background, so that it is back at once.
    sync({m_selected});
    if (on && tile.shown)
        showTitle(m_selected);
    emit selectionChanged();
}

void GridView::showTitle(int index)
{
    m_tiles.at(index).stream->view->showBanner(m_tiles.at(index).shown->title()
                                               + QStringLiteral("  ·  ") + qualityText(index));
}

QString GridView::qualityText(int tile) const
{
    return wantsSubStream(tile) ? QStringLiteral("LQ") : QStringLiteral("HQ");
}

bool GridView::wantsSubStream(int tile) const
{
    const bool small = isSmallTile(m_layout, tile) && !(m_enlarged && tile == m_selected);
    return small != m_tiles.at(tile).reverseQuality;
}

bool GridView::usesSubStream() const { return wantsSubStream(m_selected); }

void GridView::setSubStream(bool on)
{
    if (on == usesSubStream())
        return;
    m_tiles[m_selected].reverseQuality = !m_tiles[m_selected].reverseQuality;
    sync({m_selected});
    emit selectionChanged();
}

void GridView::setSound(bool on)
{
    m_sound = on;
    updateSound();
}

void GridView::updateSound()
{
    const Stream *audible = m_sound ? m_tiles.at(m_selected).stream : nullptr;
    for (const auto &stream : m_streams)
        stream->view->player().setMuted(stream.get() != audible);
}

void GridView::reconnect()
{
    restart(*m_tiles.at(m_selected).stream);
    sync({m_selected});
}

void GridView::refreshDevice(const Device &device)
{
    m_verified.removeIf([&](const Device &d) { return d.isSameAs(device); });
    const auto access = m_lookup(device);
    bool changed = false;
    for (Tile &tile : m_tiles) {
        for (auto *camera : {&tile.assigned, &tile.shown}) {
            if (!*camera || !(*camera)->device.isSameAs(device) || !access)
                continue;
            (*camera)->device = access->device;
            for (const Channel &channel : access->channels) {
                if (channel.number == (*camera)->channel)
                    (*camera)->name = channel.name;
            }
            changed = true;
        }
    }
    for (const auto &stream : m_streams) {
        if (stream->camera && stream->camera->device.isSameAs(device)
            && stream->view->player().state() != State::Playing)
            stop(*stream);
    }
    syncAll();
    if (changed)
        emit contentChanged();
}

void GridView::removeDevice(const Device &device)
{
    for (Tile &tile : m_tiles) {
        for (auto *camera : {&tile.assigned, &tile.shown}) {
            if (*camera && (*camera)->device.isSameAs(device))
                camera->reset();
        }
    }
    for (GridContent &content : m_background)
        content.removeDevice(device);
    syncAll();
    emit contentChanged();
    emit selectionChanged();
}

// The address may have changed since the camera was put into its scene.
Camera GridView::withCurrentAddress(const Camera &camera) const
{
    Camera result = camera;
    if (const auto access = m_lookup(camera.device))
        result.device = access->device;
    return result;
}

bool GridView::Stream::plays(const Camera &wanted, bool wantedSubStream) const
{
    return camera && camera->isSameAs(wanted) && isSameAddress(camera->device, wanted.device)
        && subStream == wantedSubStream;
}

bool GridView::isAttached(const Stream *stream) const { return tileOf(stream) >= 0; }

int GridView::tileOf(const Stream *stream) const
{
    for (int i = 0; i < maxTiles; ++i) {
        if (m_tiles.at(i).stream == stream)
            return i;
    }
    return -1;
}

// An unused stream; there are never more than were needed at the same time.
GridView::Stream *GridView::freeStream()
{
    for (const auto &stream : m_streams) {
        if (!stream->camera && !isAttached(stream.get()))
            return stream.get();
    }
    m_streams.push_back(std::make_unique<Stream>());
    Stream *stream = m_streams.back().get();
    stream->view = new LiveView(this);
    connect(&stream->view->player(), &VlcPlayer::stateChanged, this,
            [this, stream] { playerChanged(*stream); });
    return stream;
}

void GridView::syncAll()
{
    QList<int> all(maxTiles);
    std::iota(all.begin(), all.end(), 0);
    sync(all);
}

// Gives tiles the streams of what they are supposed to show. Streams that are already running
// for another scene or tile are taken over, so the picture is there without connecting again.
void GridView::sync(const QList<int> &tiles)
{
    QList<int> open;
    for (const int index : tiles) {
        Tile &tile = m_tiles[index];
        const bool wanted = tile.shown && index < tileCount(m_layout) && !m_suspended;
        if (wanted && tile.stream->plays(withCurrentAddress(*tile.shown), wantsSubStream(index)))
            continue;
        // Everything has to be released first, because tiles may exchange their streams.
        if (tile.stream->camera) {
            tile.stream->view->hideBanner();
            tile.stream = nullptr;
        }
        open.append(index);
    }
    for (const int index : std::as_const(open)) {
        Tile &tile = m_tiles[index];
        const bool wanted = tile.shown && index < tileCount(m_layout) && !m_suspended;
        if (wanted) {
            const Camera camera = withCurrentAddress(*tile.shown);
            const bool subStream = wantsSubStream(index);
            const auto running = std::ranges::find_if(m_streams, [&](const auto &stream) {
                return stream->plays(camera, subStream) && !isAttached(stream.get());
            });
            if (running != m_streams.end()) {
                tile.stream = running->get();
                continue;
            }
            if (!tile.stream)
                tile.stream = freeStream();
            if (m_lookup(camera.device))
                start(*tile.stream, camera, subStream);
            else
                tile.stream->view->setIdleText(
                    tr("Anmeldung nötig.\nBitte links das Gerät öffnen."));
        } else {
            if (!tile.stream)
                tile.stream = freeStream();
            tile.stream->view->setIdleText(
                tr("Kamera hierher ziehen,\nlinks doppelklicken oder Rechtsklick"));
        }
    }
    m_sinceSync.start();
    for (Tile &tile : m_tiles)
        updateIdleColor(tile);
    updateBackground();
    updateSound();
    arrange();
    emit streamsChanged();
}

// Keeps the streams of the other scenes running, and those of the grid behind an enlarged tile.
void GridView::updateBackground()
{
    struct Wish
    {
        Camera camera;
        bool subStream;
    };
    QList<Wish> wishes;
    // A camera that several scenes show is needed only once.
    const auto addScene = [&](const GridContent &content) {
        QList<Wish> known = wishes;
        for (int i = 0; i < tileCount(content.layout); ++i) {
            if (!content.cameras.at(i))
                continue;
            const Wish wish{withCurrentAddress(*content.cameras.at(i)),
                            isSmallTile(content.layout, i)};
            const auto found = std::ranges::find_if(known, [&](const Wish &other) {
                return other.camera.isSameAs(wish.camera) && other.subStream == wish.subStream;
            });
            if (found != known.end())
                known.erase(found);
            else
                wishes.append(wish);
        }
    };
    if (!m_suspended) {
        addScene(content());
        for (const GridContent &content : std::as_const(m_background))
            addScene(content);
    }

    const auto fulfil = [&](const Stream &stream) {
        const auto found = std::ranges::find_if(wishes, [&](const Wish &wish) {
            return stream.plays(wish.camera, wish.subStream);
        });
        if (found == wishes.end())
            return false;
        wishes.erase(found);
        return true;
    };
    int count = 0;
    for (const Tile &tile : std::as_const(m_tiles)) {
        if (tile.stream->camera) {
            fulfil(*tile.stream);
            ++count;
        }
    }
    // The scenes that come next are at the front.
    if (wishes.size() > maxStreams - count)
        wishes.resize(std::max(0, maxStreams - count));
    for (const auto &stream : m_streams) {
        if (stream->camera && !isAttached(stream.get()) && !fulfil(*stream))
            stop(*stream);
    }
    for (const Wish &wish : std::as_const(wishes)) {
        if (m_lookup(wish.camera.device))
            start(*freeStream(), wish.camera, wish.subStream);
    }
}

void GridView::start(Stream &stream, const Camera &camera, bool subStream)
{
    stream.camera = camera;
    stream.subStream = subStream;
    stream.queued = true;
    stream.waiting = false;
    stream.view->setIdleText(tr("Verbinde …"));
    if (!m_openTimer.isActive())
        m_openTimer.start();
}

void GridView::stop(Stream &stream)
{
    const auto previous = stream.camera;
    stream.camera.reset();
    stream.queued = false;
    stream.waiting = false;
    stream.view->player().close();
    // It may have been the one the others were waiting for.
    if (previous && !isProbing(previous->device))
        releaseWaiting(previous->device);
}

void GridView::restart(Stream &stream)
{
    if (!stream.camera)
        return;
    const Camera camera = *stream.camera;
    stop(stream);
    if (m_lookup(camera.device))
        start(stream, camera, stream.subStream);
}

// Opens the next queued stream. As long as it is not known whether a login works, only one
// stream per device tries it: sixteen with an outdated password would lock the account.
void GridView::openNext()
{
    QList<Stream *> order;
    for (const Tile &tile : std::as_const(m_tiles))
        order.append(tile.stream);
    const bool visibleLoading = std::ranges::any_of(order, [](const Stream *stream) {
        return stream->camera
            && (stream->queued || stream->view->player().state() == State::Connecting);
    });
    bool heldBack = false;
    for (const auto &stream : m_streams) {
        if (isAttached(stream.get()))
            continue;
        // What the user is waiting for comes first.
        if (visibleLoading && m_sinceSync.elapsed() < 6000)
            heldBack = heldBack || stream->queued;
        else
            order.append(stream.get());
    }

    for (Stream *stream : std::as_const(order)) {
        if (!stream->queued)
            continue;
        const Camera camera = *stream->camera;
        const bool verified = std::ranges::any_of(
            m_verified, [&](const Device &d) { return d.isSameAs(camera.device); });
        stream->queued = false;
        if (!verified && isProbing(camera.device)) {
            stream->waiting = true;
            continue;
        }
        const auto access = m_lookup(camera.device);
        if (!access) {
            stream->camera.reset();
            stream->view->setIdleText(tr("Anmeldung nötig.\nBitte links das Gerät öffnen."));
            continue;
        }
        stream->view->player().open(
            access->device.stream(camera.channel, stream->subStream, access->credentials));
        return;
    }
    if (!heldBack)
        m_openTimer.stop();
}

// Whether a stream is trying the login of this device at the moment.
bool GridView::isProbing(const Device &device) const
{
    return std::ranges::any_of(m_streams, [&](const auto &stream) {
        return stream->camera && !stream->queued && !stream->waiting
            && stream->camera->device.isSameAs(device)
            && stream->view->player().state() != State::Idle
            && stream->view->player().state() != State::Failed;
    });
}

void GridView::releaseWaiting(const Device &device)
{
    for (const auto &stream : m_streams) {
        if (stream->waiting && stream->camera->device.isSameAs(device)) {
            stream->waiting = false;
            stream->queued = true;
            m_openTimer.start();
        }
    }
}

void GridView::playerChanged(Stream &stream)
{
    const VlcPlayer &player = stream.view->player();
    if (stream.camera) {
        const Device device = stream.camera->device;
        if (player.error() == Error::LoginRejected) {
            m_verified.removeIf([&](const Device &d) { return d.isSameAs(device); });
            emit loginRejected(device); // from now on the lookup finds no login
            // None of the others may try the same login.
            for (const auto &other : m_streams) {
                if (other.get() != &stream && other->camera
                    && other->camera->device.isSameAs(device)
                    && other->view->player().state() != State::Playing) {
                    other->waiting = false; // stop() must not wake them up again
                    other->queued = false;
                    stop(*other);
                }
            }
            syncAll();
        } else if (player.state() == State::Playing || player.error() == Error::StreamRejected
                   || player.error() == Error::NoPicture) {
            // The device got past the login.
            if (std::ranges::none_of(m_verified,
                                     [&](const Device &d) { return d.isSameAs(device); }))
                m_verified.append(device);
            releaseWaiting(device);
        }
    }
    const int tile = tileOf(&stream);
    if (tile >= 0)
        update(m_tiles.at(tile).area);
    if (tile == m_selected)
        emit selectedStateChanged();
    emit streamsChanged();
}

GridView::StreamCount GridView::streamCount() const
{
    StreamCount count;
    for (const auto &stream : m_streams) {
        if (!stream->camera)
            continue;
        const int tile = tileOf(stream.get());
        const bool visible = tile >= 0 && (!m_enlarged || tile == m_selected);
        if (stream->view->player().state() != State::Playing)
            ++count.pending;
        else if (visible)
            ++count.visible;
        else
            ++count.background;
    }
    return count;
}

void GridView::setDark(bool on)
{
    m_dark = on;
    for (Tile &tile : m_tiles)
        updateIdleColor(tile);
    update();
}

void GridView::updateIdleColor(Tile &tile)
{
    tile.stream->view->setIdleColor(tile.shown || m_dark ? QColor::fromRgba(Theme::tile)
                                                 : Theme::colors().emptyTile);
}

void GridView::arrange()
{
    const auto areas = tileAreas(m_layout, rect());
    const bool framed = tileCount(m_layout) > 1 && !m_enlarged;
    for (int i = 0; i < maxTiles; ++i) {
        Tile &tile = m_tiles[i];
        const bool visible = m_enlarged ? i == m_selected : i < areas.size();
        tile.area = !visible ? QRect() : m_enlarged ? rect() : areas.at(i);
        if (visible) {
            const int side = gap + frame;
            tile.stream->view->setGeometry(framed ? tile.area.adjusted(side, side + captionHeight(), -side,
                                                               -gap - bottomEdge)
                                          : tile.area);
        }
        tile.stream->view->setVisible(visible);
    }
    for (const auto &stream : m_streams) {
        if (!isAttached(stream.get()))
            stream->view->hide();
    }
    update();
}

int GridView::captionHeight() const { return fontMetrics().height() + 8; }

void GridView::resizeEvent(QResizeEvent *) { arrange(); }

void GridView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), m_dark ? QColor(Qt::black) : Theme::colors().window);
    if (tileCount(m_layout) == 1 || m_enlarged)
        return;
    painter.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < tileCount(m_layout); ++i) {
        const Tile &tile = m_tiles.at(i);
        const bool selected = i == m_selected;
        const bool empty = !tile.shown && !m_dark;
        const QColor line = selected ? QColor::fromRgba(Theme::accent)
            : empty                  ? Theme::colors().border
                                     : QColor::fromRgba(Theme::tile);
        painter.setPen(QPen(line, frame));
        painter.setBrush(empty ? Theme::colors().emptyTile : QColor::fromRgba(Theme::tile));
        painter.drawRoundedRect(tile.area.adjusted(gap, gap, -gap, -gap), 8, 8);
        if (!tile.shown)
            continue;

        QRect caption(tile.area.left() + gap + 10, tile.area.top() + gap + frame,
                      tile.area.width() - 2 * gap - 20, captionHeight());
        QColor state = QColor::fromRgba(Theme::busy);
        switch (tile.stream->view->player().state()) {
        case State::Playing: state = QColor::fromRgba(Theme::good); break;
        case State::Failed: state = QColor::fromRgba(Theme::bad); break;
        case State::Reconnecting: state = QColor::fromRgba(Theme::bad); break;
        case State::Idle:
            if (!tile.stream->camera)
                state = Theme::colors().mutedText;
            break;
        case State::Connecting: break;
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(state);
        painter.drawEllipse(QRect(caption.left(), caption.center().y() - 3, 8, 8));
        caption.setLeft(caption.left() + 15);
        // "HQ" stands out, "LQ" is the normal case in a grid.
        const QString quality = qualityText(i);
        const bool high = !wantsSubStream(i);
        const int badgeWidth = fontMetrics().horizontalAdvance(quality) + 10;
        const QString title = fontMetrics().elidedText(tile.shown->title(), Qt::ElideRight,
                                                       caption.width() - badgeWidth - 8);
        painter.setPen(Qt::white);
        painter.drawText(caption, Qt::AlignVCenter, title);
        const int badgeHeight = fontMetrics().height();
        const QRect badge(caption.left() + fontMetrics().horizontalAdvance(title) + 8,
                          caption.center().y() - badgeHeight / 2 + 1, badgeWidth, badgeHeight);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor::fromRgba(high ? Theme::accent : Theme::badge));
        painter.drawRoundedRect(badge, 4, 4);
        painter.setPen(high ? QColor(Qt::white) : QColor(0xc3, 0xcb, 0xd8));
        painter.drawText(badge, Qt::AlignCenter, quality);
    }
}

int GridView::tileAt(const QPoint &position) const
{
    for (int i = 0; i < maxTiles; ++i) {
        if (m_tiles.at(i).area.contains(position))
            return i;
    }
    return -1;
}

void GridView::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    m_pressTile = event->button() == Qt::LeftButton ? tileAt(event->position().toPoint()) : -1;
    m_pressPosition = event->position().toPoint();
    select(tileAt(m_pressPosition));
}

void GridView::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton) || m_pressTile < 0 || m_enlarged
        || !m_tiles.at(m_pressTile).assigned
        || (event->position().toPoint() - m_pressPosition).manhattanLength()
            < QApplication::startDragDistance())
        return;
    auto *data = new QMimeData;
    data->setData(tileMimeType(), QByteArray::number(m_pressTile));
    m_pressTile = -1;
    auto *drag = new QDrag(this);
    drag->setMimeData(data);
    drag->exec(Qt::MoveAction);
}

void GridView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_pressTile = -1;
    select(tileAt(event->position().toPoint()));
    emit activated();
}

void GridView::contextMenuEvent(QContextMenuEvent *event)
{
    if (event->reason() == QContextMenuEvent::Mouse) {
        select(tileAt(event->pos()));
        emit menuRequested(event->globalPos());
    } else {
        emit menuRequested(mapToGlobal(m_tiles.at(m_selected).area.center()));
    }
}

void GridView::keyPressEvent(QKeyEvent *event)
{
    const auto move = [&](int dx, int dy) {
        if (m_enlarged)
            return;
        // Look for the tile next to the edge, which also works for tiles of different sizes.
        const QRect area = m_tiles.at(m_selected).area;
        const QPoint from(dx < 0 ? area.left() - 4 : dx > 0 ? area.right() + 4 : area.left() + 8,
                          dy < 0 ? area.top() - 4 : dy > 0 ? area.bottom() + 4 : area.top() + 8);
        select(tileAt(from));
    };
    switch (event->key()) {
    case Qt::Key_Left: move(-1, 0); break;
    case Qt::Key_Right: move(1, 0); break;
    case Qt::Key_Up: move(0, -1); break;
    case Qt::Key_Down: move(0, 1); break;
    case Qt::Key_Return:
    case Qt::Key_Enter: emit activated(); break;
    case Qt::Key_Delete: setCamera(m_selected, std::nullopt); break;
    default: QWidget::keyPressEvent(event);
    }
}

void GridView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(cameraMimeType())
        || event->mimeData()->hasFormat(tileMimeType()))
        event->acceptProposedAction();
}

void GridView::dragMoveEvent(QDragMoveEvent *event)
{
    if (tileAt(event->position().toPoint()) >= 0)
        event->acceptProposedAction();
    else
        event->ignore();
}

void GridView::dropEvent(QDropEvent *event)
{
    const int target = tileAt(event->position().toPoint());
    if (target < 0)
        return;
    if (event->mimeData()->hasFormat(tileMimeType())) {
        const int source = event->mimeData()->data(tileMimeType()).toInt();
        if (source < 0 || source >= maxTiles)
            return;
        swapCameras(source, target);
    } else {
        const auto camera = Json::toCamera(
            QJsonDocument::fromJson(event->mimeData()->data(cameraMimeType())).object());
        if (!camera)
            return;
        setCamera(target, camera);
    }
    event->acceptProposedAction();
    select(target);
}
