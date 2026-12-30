#include "ui/PlaybackGrid.h"

#include "storage/Json.h"
#include "ui/GridView.h"
#include "ui/LiveView.h"
#include "ui/Theme.h"
#include "ui/TileFrame.h"

#include <QApplication>
#include <QDrag>
#include <QJsonDocument>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>

PlaybackGrid::PlaybackGrid(QWidget *parent)
    : QWidget(parent), m_cameras(maxTiles), m_areas(maxTiles)
{
    setAcceptDrops(true);
    setMinimumSize(320, 180);
    for (int i = 0; i < maxTiles; ++i) {
        auto *view = new LiveView(this);
        view->setIdleColor(QColor::fromRgba(Theme::tile));
        m_views.append(view);
        connect(&view->player(), &VlcPlayer::stateChanged, this, qOverload<>(&QWidget::update));
        connect(view, &LiveView::zoomChanged, this, qOverload<>(&QWidget::update));
    }
    arrange();
}

void PlaybackGrid::setCamera(int tile, const std::optional<Camera> &camera)
{
    const auto &before = m_cameras.at(tile);
    if (!camera || !before || !camera->isSameAs(*before))
        m_views[tile]->setZoom({});
    m_cameras[tile] = camera;
    update();
}

void PlaybackGrid::setLayout(GridLayout layout)
{
    m_layout = layout;
    m_enlarged = false;
    const bool gone = m_selected >= count();
    if (gone)
        m_selected = 0;
    arrange();
    if (gone)
        emit selectionChanged();
}

void PlaybackGrid::select(int tile)
{
    if (tile < 0 || tile >= count() || tile == m_selected || m_enlarged)
        return;
    m_selected = tile;
    update();
    emit selectionChanged();
}

void PlaybackGrid::setEnlarged(bool on)
{
    m_enlarged = on && count() > 1;
    arrange();
}

void PlaybackGrid::arrange()
{
    const auto areas = tileAreas(m_layout, rect());
    for (int i = 0; i < maxTiles; ++i) {
        const bool visible = m_enlarged ? i == m_selected : i < areas.size();
        m_areas[i] = !visible ? QRect() : m_enlarged ? rect() : areas.at(i);
        if (visible)
            m_views[i]->setGeometry(m_enlarged || count() == 1
                                        ? m_areas[i]
                                        : TileFrame::pictureArea(m_areas[i], fontMetrics()));
        m_views[i]->setVisible(visible);
    }
    update();
}

int PlaybackGrid::tileAt(const QPoint &position) const
{
    for (int i = 0; i < maxTiles; ++i) {
        if (m_areas.at(i).contains(position))
            return i;
    }
    return -1;
}

void PlaybackGrid::resizeEvent(QResizeEvent *) { arrange(); }

void PlaybackGrid::paintEvent(QPaintEvent *)
{
    if (m_enlarged || count() == 1)
        return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < count(); ++i) {
        const auto &camera = m_cameras.at(i);
        const auto state = m_views.at(i)->player().state();
        // The tiles stay dark in the light design as well, like the pictures in them.
        TileFrame frame{.area = m_areas.at(i), .selected = i == m_selected, .dark = true,
                        .empty = !camera};
        if (camera) {
            frame.title = camera->title();
            frame.badge = m_views.at(i)->zoomText();
            frame.state = state == VlcPlayer::State::Idle ? QColor(0x98, 0xa3, 0xb5)
                                                          : TileFrame::stateColor(state);
        }
        frame.paint(painter);
    }
}

void PlaybackGrid::mousePressEvent(QMouseEvent *event)
{
    m_pressPosition = event->position().toPoint();
    m_pressTile = event->button() == Qt::LeftButton ? tileAt(m_pressPosition) : -1;
    select(tileAt(m_pressPosition));
    event->ignore(); // the playback view takes the focus
}

void PlaybackGrid::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton) || m_pressTile < 0 || m_enlarged || count() == 1
        || !m_cameras.at(m_pressTile)
        || (event->position().toPoint() - m_pressPosition).manhattanLength()
            < QApplication::startDragDistance())
        return;
    auto *data = new QMimeData;
    data->setData(GridView::tileMimeType(), QByteArray::number(std::exchange(m_pressTile, -1)));
    auto *drag = new QDrag(this);
    drag->setMimeData(data);
    drag->exec(Qt::MoveAction);
}

void PlaybackGrid::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && tileAt(event->position().toPoint()) == m_selected)
        emit activated();
}

void PlaybackGrid::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(GridView::cameraMimeType())
        || event->mimeData()->hasFormat(GridView::tileMimeType()))
        event->acceptProposedAction();
}

void PlaybackGrid::dragMoveEvent(QDragMoveEvent *event)
{
    event->setAccepted(tileAt(event->position().toPoint()) >= 0);
}

void PlaybackGrid::dropEvent(QDropEvent *event)
{
    const int target = tileAt(event->position().toPoint());
    if (target < 0)
        return;
    if (event->mimeData()->hasFormat(GridView::tileMimeType())) {
        bool ok = false;
        const int source = event->mimeData()->data(GridView::tileMimeType()).toInt(&ok);
        if (!ok || source < 0 || source >= count() || source == target)
            return;
        event->acceptProposedAction();
        emit tileDropped(source, target);
    } else if (const auto camera = Json::toCamera(QJsonDocument::fromJson(
                   event->mimeData()->data(GridView::cameraMimeType())).object())) {
        event->acceptProposedAction();
        emit cameraDropped(target, *camera);
    }
}
