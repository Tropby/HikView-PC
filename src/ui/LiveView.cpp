#include "ui/LiveView.h"

#include "ui/Theme.h"

#include <QLabel>
#include <QPainter>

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
        m_banner->raise(); // every connection creates a new video window
        update();
    });
}

LiveView::~LiveView() = default;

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
        result.append(withoutBorder(i < 0 ? view->m_picture : images.value(i)));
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
        const QSize fitting = m_picture.size().scaled(size(), Qt::KeepAspectRatio);
        QRect target(QPoint(), fitting);
        target.moveCenter(rect().center());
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

