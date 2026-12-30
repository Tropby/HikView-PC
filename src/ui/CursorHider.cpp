#include "ui/CursorHider.h"

#include <QApplication>
#include <QCursor>

CursorHider::CursorHider(QObject *parent) : QObject(parent)
{
    // Mouse events do not tell: they also arrive when something moves below the pointer.
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &CursorHider::check);
}

void CursorHider::setActive(bool on)
{
    m_sinceMoved.start();
    m_position = QCursor::pos();
    if (on) {
        m_timer.start();
    } else {
        m_timer.stop();
        setHidden(false);
    }
}

void CursorHider::check()
{
    const QPoint position = QCursor::pos();
    // On some surfaces a mouse trembles by itself.
    const bool moved = (position - m_position).manhattanLength() > 3;
    const bool needed = moved || QApplication::mouseButtons() != Qt::NoButton
        || QApplication::activePopupWidget() || QApplication::activeModalWidget()
        || QApplication::applicationState() != Qt::ApplicationActive;
    if (moved)
        m_position = position;
    if (needed)
        m_sinceMoved.start();
    setHidden(m_sinceMoved.elapsed() > 3000);
}

void CursorHider::setHidden(bool on)
{
    if (on == m_hidden)
        return;
    m_hidden = on;
    if (on)
        QApplication::setOverrideCursor(Qt::BlankCursor);
    else
        QApplication::restoreOverrideCursor();
}
