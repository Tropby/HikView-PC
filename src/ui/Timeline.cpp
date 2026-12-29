#include "ui/Timeline.h"

#include "ui/Theme.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {
constexpr int margin = 10;
constexpr double shortest = 600; // seconds that can fill the whole width
}

Timeline::Timeline(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(tr("Zeitleiste"));
}

QSize Timeline::sizeHint() const { return {600, 2 * fontMetrics().height() + 34}; }

void Timeline::setDay(const QDateTime &midnight)
{
    m_midnight = midnight;
    m_recordings.clear();
    m_position = {};
    update();
}

void Timeline::setRecordings(const QList<Recording> &recordings)
{
    m_recordings = recordings;
    update();
}

void Timeline::setPosition(const QDateTime &position)
{
    const double before = m_position.isValid() ? xOf(m_position) : -1;
    m_position = position;
    const double x = xOf(position);
    // Turn the page when the position leaves the visible part, not when the user moved it away.
    if (m_length < day && m_press < 0 && x > width() - margin && before <= width() - margin
        && before >= margin)
        setVisiblePart(double(m_midnight.secsTo(position)) - m_length * 0.1, m_length);
    update();
}

QDateTime Timeline::timeAt(double x) const
{
    const double part = (x - margin) / std::max(1, width() - 2 * margin);
    const double seconds = std::clamp(m_first + part * m_length, 0.0, day - 1);
    return m_midnight.addSecs(qint64(seconds));
}

double Timeline::xOf(const QDateTime &time) const
{
    const double seconds = double(m_midnight.msecsTo(time)) / 1000;
    return margin + (seconds - m_first) / m_length * (width() - 2 * margin);
}

void Timeline::setVisiblePart(double first, double length)
{
    m_length = std::clamp(length, shortest, day);
    m_first = std::clamp(first, 0.0, day - m_length);
    update();
}

void Timeline::paintEvent(QPaintEvent *)
{
    const auto &colors = Theme::colors();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const int text = fontMetrics().height();
    const QRectF bar(margin, text + 6, width() - 2 * margin, 22);

    painter.setPen(QPen(colors.border, 1));
    painter.setBrush(colors.surface);
    painter.drawRoundedRect(bar, 5, 5);

    painter.save();
    painter.setClipRect(bar.adjusted(1, 1, -1, -1));
    painter.setPen(Qt::NoPen);
    // What was recorded because of an event must not disappear below the rest.
    for (const bool event : {false, true}) {
        for (const Recording &recording : m_recordings) {
            if (recording.event != event)
                continue;
            const double left = xOf(recording.start);
            painter.fillRect(QRectF(left, bar.top() + 1, std::max(1.5, xOf(recording.end) - left),
                                    bar.height() - 2),
                             QColor::fromRgba(event ? Theme::busy : Theme::recording));
        }
    }
    painter.restore();

    // As many labels as fit.
    static constexpr int steps[] = {60, 300, 600, 900, 1800, 3600, 7200, 10800, 21600, 43200};
    const double perSecond = bar.width() / m_length;
    int step = steps[std::size(steps) - 1];
    for (const int candidate : steps) {
        if (candidate * perSecond >= fontMetrics().horizontalAdvance(QStringLiteral("00:00")) + 18) {
            step = candidate;
            break;
        }
    }
    for (int s = int(std::ceil(m_first / step)) * step; s <= m_first + m_length; s += step) {
        const double x = margin + (s - m_first) * perSecond;
        painter.setPen(colors.strongBorder);
        painter.drawLine(QPointF(x, bar.bottom()), QPointF(x, bar.bottom() + 4));
        painter.setPen(colors.mutedText);
        const QString label = QStringLiteral("%1:%2").arg(s / 3600, 2, 10, QChar(u'0'))
                                  .arg(s / 60 % 60, 2, 10, QChar(u'0'));
        const double width = fontMetrics().horizontalAdvance(label);
        painter.drawText(QPointF(std::clamp(x - width / 2, 0.0, this->width() - width),
                                 bar.bottom() + 5 + fontMetrics().ascent()), label);
    }

    const auto mark = [&](double x, const QColor &color, const QString &label) {
        if (x < margin - 1 || x > width() - margin + 1)
            return;
        painter.setPen(QPen(color, 2));
        painter.drawLine(QPointF(x, bar.top() - 3), QPointF(x, bar.bottom() + 3));
        const double width = fontMetrics().horizontalAdvance(label) + 10;
        const QRectF box(std::clamp(x - width / 2, 0.0, this->width() - width), 0, width, text + 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRoundedRect(box, 4, 4);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, label);
    };
    const auto clock = [](const QDateTime &time) { return time.toString(QStringLiteral("HH:mm:ss")); };
    if (m_position.isValid())
        mark(xOf(m_position), QColor::fromRgba(Theme::accent), clock(m_position));
    if (m_hover >= 0 && !m_dragging)
        mark(m_hover, QColor::fromRgba(Theme::badge), clock(timeAt(m_hover)));
}

void Timeline::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_press = event->position().x();
    m_pressFirst = m_first;
    m_dragging = false;
}

void Timeline::mouseMoveEvent(QMouseEvent *event)
{
    m_hover = std::clamp(event->position().x(), double(margin), double(width() - margin));
    if (m_press >= 0 && m_length < day) {
        const double moved = event->position().x() - m_press;
        m_dragging = m_dragging || std::abs(moved) >= QApplication::startDragDistance();
        if (m_dragging)
            setVisiblePart(m_pressFirst - moved / (width() - 2 * margin) * m_length, m_length);
    }
    update();
}

void Timeline::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || m_press < 0)
        return;
    m_press = -1;
    if (!std::exchange(m_dragging, false) && m_midnight.isValid())
        emit timeChosen(timeAt(event->position().x()));
    update();
}

void Timeline::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}

void Timeline::wheelEvent(QWheelEvent *event)
{
    event->accept();
    // The moment below the mouse stays where it is.
    const double part = std::clamp((event->position().x() - margin) / std::max(1, width() - 2 * margin),
                                   0.0, 1.0);
    const double time = m_first + part * m_length;
    const double length =
        std::clamp(m_length * std::pow(0.75, event->angleDelta().y() / 120.0), shortest, day);
    setVisiblePart(time - part * length, length);
}
