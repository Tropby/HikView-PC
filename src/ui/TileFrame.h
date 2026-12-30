#pragma once

#include "player/VlcPlayer.h"

#include <QColor>
#include <QFontMetrics>
#include <QRect>
#include <QString>

class QPainter;

// Frame and caption of a tile, the same for live pictures and recordings.
struct TileFrame
{
    QRect area;
    bool selected = false;
    bool dark = false;   // surroundings
    bool empty = false;  // no camera, hence no caption
    QString title = {};
    QColor state = {};      // dot in front of the title
    QString badge = {};     // behind the title; may be empty
    bool strongBadge = false;
    QString alarm = {};     // on the right, with a bright line around the tile; may be empty

    void paint(QPainter &painter) const;

    static QColor stateColor(VlcPlayer::State state);
    // What is left for the picture.
    static QRect pictureArea(const QRect &area, const QFontMetrics &font);
};
