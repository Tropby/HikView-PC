#include "ui/LiveView.h"

#include "ui/Theme.h"

#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include <windows.h>

namespace {

// Cuts off the black bars beside or above and below the video. They are equally wide.
QImage withoutBorder(const QImage &source)
{
    const QImage image = source.convertToFormat(QImage::Format_RGB32);
    const int width = image.width();
    const int height = image.height();
    const auto isBlack = [&](int x, int y) { return (image.pixel(x, y) & 0xFFFFFF) == 0; };
    const auto blackRow = [&](int y) {
        for (int x = 0; x < width; ++x) {
            if (!isBlack(x, y))
                return false;
        }
        return true;
    };
    const auto blackColumn = [&](int x) {
        for (int y = 0; y < height; ++y) {
            if (!isBlack(x, y))
                return false;
        }
        return true;
    };
    int top = 0;
    while (top < height / 2 && blackRow(top) && blackRow(height - 1 - top))
        ++top;
    int left = 0;
    while (left < width / 2 && blackColumn(left) && blackColumn(width - 1 - left))
        ++left;
    if (top >= height / 2 || left >= width / 2)
        return image; // all black
    return image.copy(left, top, width - 2 * left, height - 2 * top);
}

} // namespace

LiveView::LiveView(QWidget *parent)
    : QWidget(parent)
    , m_banner(new QLabel(this))
    , m_player(std::make_unique<VlcPlayer>(this))
{
    // The video is a native window, which only another native window can cover.
    m_banner->setAttribute(Qt::WA_NativeWindow);
    m_banner->setAutoFillBackground(true);
    m_banner->setTextFormat(Qt::PlainText);
    m_banner->setStyleSheet(QStringLiteral(
        "background: #171c25; color: white; padding: 6px 12px; font-size: 14pt"));
    m_banner->move(16, 16);
    m_banner->hide();
    m_bannerTimer.setSingleShot(true);
    m_bannerTimer.setInterval(3000);
    connect(&m_bannerTimer, &QTimer::timeout, m_banner, &QWidget::hide);

    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(m_player.get(), &VlcPlayer::stateChanged, this, [this] {
        if (m_player->state() == VlcPlayer::State::Playing)
            applyZoom(); // the new picture may have other proportions
        m_banner->raise(); // every connection creates a new video window
        update();
    });
}

LiveView::~LiveView() = default;

// The part of the picture that the view covers. It goes beyond 0 to 1 where bars are visible.
QRectF LiveView::visibleArea() const
{
    if (m_pictureSize.isEmpty() || size().isEmpty())
        return {0, 0, 1, 1};
    const double scale = m_zoom.factor * std::min(width() / m_pictureSize.width(),
                                                  height() / m_pictureSize.height());
    QRectF area(0, 0, width() / (scale * m_pictureSize.width()),
                height() / (scale * m_pictureSize.height()));
    const auto within = [](double center, double length) {
        return length >= 1 ? 0.5 : std::clamp(center, length / 2, 1 - length / 2);
    };
    area.moveCenter({within(m_zoom.center.x(), area.width()),
                     within(m_zoom.center.y(), area.height())});
    return area;
}

void LiveView::applyZoom()
{
    if (const QSizeF size = m_player->pictureSize(); !size.isEmpty())
        m_pictureSize = size;
    const QRectF area = visibleArea();
    m_zoom.center = area.center();
    m_player->setSection(isZoomed() ? area & QRectF(0, 0, 1, 1) : QRectF());
    update();
}

void LiveView::setZoom(const Zoom &zoom)
{
    const Zoom before = m_zoom;
    m_zoom = zoom;
    m_zoom.factor = std::clamp(zoom.factor, 1.0, maxZoom);
    applyZoom();
    if (isZoomed())
        setCursor(m_dragged ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    else
        unsetCursor();
    if (m_zoom.factor != before.factor || m_zoom.center != before.center)
        emit zoomChanged();
}

QString LiveView::zoomText() const
{
    return isZoomed() ? locale().toString(m_zoom.factor, 'f', 1) + QStringLiteral("×") : QString();
}

// Whatever is at the fixed point stays there.
void LiveView::zoomBy(double steps, const QPointF &fixedPoint)
{
    Zoom zoom = m_zoom;
    zoom.factor = std::clamp(m_zoom.factor * std::pow(1.25, steps), 1.0, maxZoom);
    if (zoom.factor < 1.01)
        zoom.factor = 1; // not quite, because of rounding
    const QRectF area = visibleArea();
    const QPointF place(fixedPoint.x() / std::max(1, width()) - 0.5,
                        fixedPoint.y() / std::max(1, height()) - 0.5);
    const double change = 1 - m_zoom.factor / zoom.factor;
    zoom.center = area.center()
        + QPointF(place.x() * area.width() * change, place.y() * area.height() * change);
    setZoom(zoom);
    if (isZoomed())
        showBanner(tr("Vergrößert: %1").arg(zoomText()));
    else
        hideBanner();
}

bool LiveView::handleZoomKey(const QKeyEvent *event)
{
    // AltGr arrives as Ctrl and Alt.
    if (!(event->modifiers() & Qt::AltModifier) || event->modifiers() & Qt::ControlModifier)
        return false;
    const auto move = [this](double x, double y) {
        const QRectF area = visibleArea();
        setZoom({m_zoom.factor, area.center() + QPointF(x * area.width(), y * area.height())});
    };
    const bool possible = hasPicture();
    switch (event->key()) {
    case Qt::Key_Plus: possible ? zoomBy(+1, rect().center()) : void(); return true;
    case Qt::Key_Minus: possible ? zoomBy(-1, rect().center()) : void(); return true;
    case Qt::Key_0: possible ? zoomBy(-100, rect().center()) : void(); return true;
    case Qt::Key_Left: move(-0.1, 0); return true;
    case Qt::Key_Right: move(0.1, 0); return true;
    case Qt::Key_Up: move(0, -0.1); return true;
    case Qt::Key_Down: move(0, 0.1); return true;
    default: return false;
    }
}

void LiveView::wheelEvent(QWheelEvent *event)
{
    if (!hasPicture() || event->angleDelta().y() == 0) {
        event->ignore();
        return;
    }
    zoomBy(event->angleDelta().y() / 120.0, event->position());
}

void LiveView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && isZoomed()) {
        m_dragged = event->position();
        setCursor(Qt::ClosedHandCursor);
    }
    event->ignore(); // the grid selects the tile
}

void LiveView::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragged || !(event->buttons() & Qt::LeftButton)) {
        event->ignore();
        return;
    }
    const QPointF moved = event->position() - *m_dragged;
    m_dragged = event->position();
    const QRectF area = visibleArea();
    setZoom({m_zoom.factor, area.center() - QPointF(moved.x() / width() * area.width(),
                                                    moved.y() / height() * area.height())});
}

void LiveView::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragged && event->button() == Qt::LeftButton) {
        m_dragged.reset();
        if (isZoomed())
            setCursor(Qt::OpenHandCursor);
    }
    event->ignore();
}

void LiveView::resizeEvent(QResizeEvent *) { applyZoom(); }

QString LiveView::statusText() const
{
    using Error = VlcPlayer::Error;

    QString text;
    switch (m_player->error()) {
    case Error::None: break;
    case Error::EngineFailed:
        text = tr("libVLC konnte nicht gestartet werden. Fehlt der Ordner „plugins“?");
        break;
    case Error::HostNotFound:
        text = tr("Der Gerätename wurde nicht gefunden.");
        break;
    case Error::Refused:
        text = tr("Das Gerät antwortet, aber nicht auf dem RTSP-Port.");
        break;
    case Error::Unreachable:
        text = tr("Das Gerät antwortet nicht. Stimmt die Adresse?");
        break;
    case Error::LoginRejected:
        text = tr("Anmeldung abgelehnt. Bitte Benutzer und Passwort prüfen.\n"
                  "Stimmen sie, am Gerät die RTSP-Authentifizierung ansehen (digest oder digest/basic).\n"
                  "Es wird nicht automatisch neu verbunden, damit das Gerät den Zugang nicht sperrt.");
        break;
    case Error::StreamRejected:
        text = tr("Das Gerät liefert diesen Stream nicht. Stimmt die Kanalnummer?");
        break;
    case Error::NoPicture:
        text = tr("Verbunden, aber es kommt kein Bild.\n"
                  "Ist am Gerät die Stream-Verschlüsselung eingeschaltet?");
        break;
    case Error::StreamLost:
        text = tr("Die Verbindung wurde unterbrochen.");
        break;
    case Error::PictureFrozen:
        text = tr("Das Bild ist stehen geblieben.");
        break;
    }

    switch (m_player->state()) {
    case VlcPlayer::State::Idle: return m_idleText;
    case VlcPlayer::State::Connecting: return tr("Verbinde …");
    case VlcPlayer::State::Playing: return tr("Verbunden");
    case VlcPlayer::State::Reconnecting: return text + u'\n' + tr("Neuer Versuch folgt …");
    case VlcPlayer::State::Failed: return text;
    }
    return text;
}

void LiveView::setIdleText(const QString &text)
{
    m_idleText = text;
    update();
}

void LiveView::setIdleColor(const QColor &color)
{
    m_idleColor = color;
    update();
}

void LiveView::showBanner(const QString &text)
{
    m_banner->setText(text);
    m_banner->resize(m_banner->sizeHint().boundedTo(size() - QSize(32, 32)));
    m_banner->show();
    m_banner->raise();
    m_bannerTimer.start();
}

void LiveView::hideBanner()
{
    m_bannerTimer.stop();
    m_banner->hide();
}

void LiveView::holdPictures(const QList<LiveView *> &views)
{
    QList<LiveView *> playing;
    for (LiveView *view : views) {
        if (view->m_player->state() == VlcPlayer::State::Playing && view->isVisible())
            playing.append(view);
    }
    const auto images = copyFromScreen(playing);
    for (qsizetype i = 0; i < images.size(); ++i) {
        playing[i]->m_picture = images[i];
        playing[i]->m_pictureArea = playing[i]->visibleArea();
        playing[i]->update();
    }
}

// libVLC could save pictures itself, but they stay empty if the graphics card has decoded them.
QList<QImage> LiveView::pictures(const QList<LiveView *> &views)
{
    QList<LiveView *> playing;
    for (LiveView *view : views) {
        if (view->m_player->state() == VlcPlayer::State::Playing && view->isVisible()) {
            view->hideBanner(); // would be in the picture
            playing.append(view);
        }
    }
    const auto images = copyFromScreen(playing);
    QList<QImage> result;
    for (const LiveView *view : views) {
        const qsizetype i = playing.indexOf(view);
        const bool single = i < 0 && view->m_pictureArea == QRectF(0, 0, 1, 1);
        result.append(single ? view->m_picture
                             : withoutBorder(i < 0 ? view->m_picture : images.value(i)));
    }
    return result;
}

// Empty if it fails.
QList<QImage> LiveView::copyFromScreen(const QList<LiveView *> &playing)
{
    QList<QImage> result;
    if (playing.isEmpty())
        return result;
    // The picture is only in the graphics memory. Windows can copy it from the whole window.
    QWidget *top = playing.first()->window();
    const auto handle = reinterpret_cast<HWND>(top->winId());
    RECT area;
    if (!GetClientRect(handle, &area) || area.right <= 0 || area.bottom <= 0)
        return result;
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, area.right, area.bottom);
    HGDIOBJ previous = SelectObject(memory, bitmap);
    constexpr UINT clientArea = 1;
    constexpr UINT withGraphicsMemory = 2;
    const bool copied = PrintWindow(handle, memory, clientArea | withGraphicsMemory);
    SelectObject(memory, previous);
    if (copied) {
        const double ratio = top->devicePixelRatio();
        const QImage whole = QImage::fromHBITMAP(bitmap);
        for (const LiveView *view : playing)
            result.append(whole.copy(QRect(view->mapTo(top, QPoint()) * ratio, view->size() * ratio)));
    }
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return result;
}

void LiveView::showPicture(const QImage &picture)
{
    m_picture = picture;
    m_pictureArea = {0, 0, 1, 1};
    if (m_pictureSize.isEmpty())
        m_pictureSize = picture.size();
    update();
}

void LiveView::dropPicture()
{
    m_picture = {};
    update();
}

bool LiveView::hasPicture() const
{
    return m_player->state() == VlcPlayer::State::Playing || !m_picture.isNull();
}

void LiveView::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const bool idle = m_player->state() == VlcPlayer::State::Idle;
    painter.fillRect(rect(), idle ? m_idleColor : QColor(Qt::black));
    if (m_player->state() == VlcPlayer::State::Playing)
        return;
    if (!m_picture.isNull()) {
        const QRectF area = visibleArea();
        const double across = width() / area.width();
        const double down = height() / area.height();
        const QRectF target((m_pictureArea.x() - area.x()) * across,
                            (m_pictureArea.y() - area.y()) * down,
                            m_pictureArea.width() * across, m_pictureArea.height() * down);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, m_picture);
        const QString text = statusText();
        if (text.isEmpty())
            return;
        // Readable on every picture.
        QRect box = painter.boundingRect(rect().adjusted(24, 24, -24, -24),
                                         Qt::AlignCenter | Qt::TextWordWrap, text);
        painter.fillRect(box.adjusted(-12, -8, 12, 8), QColor(0x17, 0x1c, 0x25, 0xd8));
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter | Qt::TextWordWrap, text);
        return;
    }
    painter.setPen(idle && m_idleColor.lightness() > 128 ? Theme::colors().mutedText
                                                         : QColor(0xd0, 0xd0, 0xd0));
    painter.drawText(rect().adjusted(8, 8, -8, -8), Qt::AlignCenter | Qt::TextWordWrap,
                     statusText());
}

