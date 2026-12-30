#include "ui/TimeField.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QRegularExpressionValidator>

#include <utility>

TimeField::TimeField(QWidget *parent) : QLineEdit(parent)
{
    setFocusPolicy(Qt::ClickFocus);
    setAlignment(Qt::AlignCenter);
    setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9:., ]{0,8}")), this));
}

QTime TimeField::parse(const QString &text)
{
    static const QRegularExpression separated(QStringLiteral("^(\\d{1,2})[:., ](\\d{1,2})(?:[:., ](\\d{1,2}))?$"));
    static const QRegularExpression digits(QStringLiteral("^(\\d{1,2})(?:(\\d\\d)(\\d\\d)?)?$"));
    const QString trimmed = text.trimmed();
    auto match = separated.match(trimmed);
    if (!match.hasMatch())
        match = digits.match(trimmed);
    if (!match.hasMatch())
        return {};
    return QTime(match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt());
}

void TimeField::setTime(const QTime &time)
{
    m_time = time;
    if (!m_editing)
        showTime();
}

void TimeField::showTime()
{
    const QString text = m_time.toString(QStringLiteral("HH:mm:ss"));
    if (text != this->text())
        setText(text);
}

bool TimeField::event(QEvent *event)
{
    // Otherwise the window would take it to leave the full screen.
    if (event->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        event->accept();
        return true;
    }
    return QLineEdit::event(event);
}

void TimeField::focusInEvent(QFocusEvent *event)
{
    QLineEdit::focusInEvent(event);
    if (m_editing)
        return; // back from another window or the context menu
    m_editing = true;
    m_entered = event->reason() == Qt::MouseFocusReason;
    selectAll();
}

void TimeField::focusOutEvent(QFocusEvent *event)
{
    QLineEdit::focusOutEvent(event);
    if (event->reason() == Qt::ActiveWindowFocusReason || event->reason() == Qt::PopupFocusReason)
        return;
    m_editing = false;
    showTime();
}

void TimeField::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter: emit chosen(parse(text())); break;
    case Qt::Key_Escape: emit cancelled(); break;
    default: QLineEdit::keyPressEvent(event);
    }
}

void TimeField::mouseReleaseEvent(QMouseEvent *event)
{
    QLineEdit::mouseReleaseEvent(event);
    // The first click selects everything, the next one places the cursor.
    if (std::exchange(m_entered, false) && !hasSelectedText())
        selectAll();
}
