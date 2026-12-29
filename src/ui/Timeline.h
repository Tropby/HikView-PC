#pragma once

#include "core/Recording.h"

#include <QWidget>

// One day with its recordings. A click chooses a moment, the wheel zooms, dragging moves
// the enlarged part.
class Timeline : public QWidget
{
    Q_OBJECT

public:
    explicit Timeline(QWidget *parent = nullptr);

    void setDay(const QDateTime &midnight);
    void setRecordings(const QList<Recording> &recordings);
    // Those of the other cameras, shown paler.
    void setOthers(const QList<Recording> &recordings);
    // A period with edges that can be dragged. Invalid times: none.
    void setRange(const QDateTime &from, const QDateTime &to);
    void setPosition(const QDateTime &position);

    QDateTime timeAt(double x) const;
    double xOf(const QDateTime &time) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {200, sizeHint().height()}; }

signals:
    void timeChosen(const QDateTime &time);
    void rangeChanged(const QDateTime &from, const QDateTime &to);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    static constexpr double day = 24 * 3600;
    void setVisiblePart(double first, double length);

    QDateTime m_midnight;
    QList<Recording> m_recordings;
    QList<Recording> m_others;
    QDateTime m_from;
    QDateTime m_to;
    enum class Edge { None, From, To };
    Edge edgeAt(double x) const;
    Edge m_edge = Edge::None; // being dragged
    QDateTime m_position;
    double m_first = 0; // seconds since midnight at the left edge
    double m_length = day;
    double m_hover = -1;
    double m_press = -1;
    double m_pressFirst = 0;
    bool m_dragging = false;
};
