#pragma once

#include <QLineEdit>
#include <QTime>

// Shows a running time of day. After a click another one can be typed in.
class TimeField : public QLineEdit
{
    Q_OBJECT

public:
    explicit TimeField(QWidget *parent = nullptr);

    // Not shown while something is being typed. Invalid: empty.
    void setTime(const QTime &time);
    // "14:35", "14:35:20", "14.35", "1435", "143520" or only the hour. Invalid: not a time.
    static QTime parse(const QString &text);

signals:
    void chosen(const QTime &time); // invalid: it was not a time
    void cancelled();

protected:
    bool event(QEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void showTime();

    QTime m_time;
    bool m_editing = false;
    bool m_entered = false; // by a mouse button that is still pressed
};
