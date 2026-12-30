#include "ui/TileFrame.h"

#include "ui/Theme.h"

#include <QPainter>

namespace {

constexpr int gap = 4;        // around every tile
constexpr int frame = 2;      // line around the selected tile
constexpr int bottomEdge = 6; // room for the rounded corners below the video

int captionHeight(const QFontMetrics &font) { return font.height() + 8; }

} // namespace

QRect TileFrame::pictureArea(const QRect &area, const QFontMetrics &font)
{
    const int side = gap + frame;
    return area.adjusted(side, side + captionHeight(font), -side, -gap - bottomEdge);
}

QColor TileFrame::stateColor(VlcPlayer::State state)
{
    switch (state) {
    case VlcPlayer::State::Playing: return QColor::fromRgba(Theme::good);
    case VlcPlayer::State::Failed:
    case VlcPlayer::State::Reconnecting: return QColor::fromRgba(Theme::bad);
    case VlcPlayer::State::Idle:
    case VlcPlayer::State::Connecting: break;
    }
    return QColor::fromRgba(Theme::busy);
}

void TileFrame::paint(QPainter &painter) const
{
    const bool pale = empty && !dark;
    const QColor line = selected ? Theme::colors().accent
        : pale                   ? Theme::colors().border
                                 : QColor::fromRgba(Theme::tile);
    painter.setPen(QPen(line, frame));
    painter.setBrush(pale ? Theme::colors().emptyTile : QColor::fromRgba(Theme::tile));
    painter.drawRoundedRect(area.adjusted(gap, gap, -gap, -gap), 8, 8);
    if (empty)
        return;
    const QColor bright = QColor::fromRgba(Theme::busy);
    if (!alarm.isEmpty()) { // around the line of the selected tile, so that both can be seen
        painter.setPen(QPen(bright, 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(area).adjusted(1.5, 1.5, -1.5, -1.5), 10, 10);
    }

    const QFontMetrics font = painter.fontMetrics();
    QRect caption(area.left() + gap + 10, area.top() + gap + frame, area.width() - 2 * gap - 20,
                  captionHeight(font));
    const int alarmWidth = font.horizontalAdvance(alarm) + 12;
    if (!alarm.isEmpty() && caption.width() > 2 * alarmWidth) {
        const QRect box(caption.right() - alarmWidth + 5, caption.center().y() - font.height() / 2 + 1,
                        alarmWidth, font.height());
        painter.setPen(Qt::NoPen);
        painter.setBrush(bright);
        painter.drawRoundedRect(box, 4, 4);
        painter.setPen(Qt::black);
        painter.drawText(box, Qt::AlignCenter, alarm);
        caption.setRight(box.left() - 8);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(state);
    painter.drawEllipse(QRect(caption.left(), caption.center().y() - 3, 8, 8));
    caption.setLeft(caption.left() + 15);
    const int badgeWidth = badge.isEmpty() ? 0 : font.horizontalAdvance(badge) + 10;
    const QString text = font.elidedText(title, Qt::ElideRight, caption.width() - badgeWidth - 8);
    painter.setPen(Qt::white);
    painter.drawText(caption, Qt::AlignVCenter, text);
    if (badge.isEmpty())
        return;
    const QRect box(caption.left() + font.horizontalAdvance(text) + 8,
                    caption.center().y() - font.height() / 2 + 1, badgeWidth, font.height());
    painter.setPen(Qt::NoPen);
    painter.setBrush(strongBadge ? Theme::colors().accent : QColor::fromRgba(Theme::badge));
    painter.drawRoundedRect(box, 4, 4);
    painter.setPen(strongBadge ? Theme::colors().onAccent : QColor(0xc3, 0xcb, 0xd8));
    painter.drawText(box, Qt::AlignCenter, badge);
}
