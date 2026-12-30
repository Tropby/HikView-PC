#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QTimer>

// Hides the mouse pointer while it is not moved.
class CursorHider : public QObject
{
    Q_OBJECT

public:
    explicit CursorHider(QObject *parent = nullptr);
    ~CursorHider() override { setActive(false); }

    void setActive(bool on);
    bool isHidden() const { return m_hidden; }

private:
    void check();
    void setHidden(bool on);

    QTimer m_timer;
    QPoint m_position;
    QElapsedTimer m_sinceMoved;
    bool m_hidden = false;
};
