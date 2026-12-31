#pragma once

#include <QList>
#include <QRect>

// The numbers are stored in the settings file.
enum class GridLayout { Single = 1, Four = 4, OnePlusFive = 6, OnePlusSeven = 8, Nine = 9, Sixteen = 16 };

inline constexpr int maxTiles = 16;

inline int tileCount(GridLayout layout) { return int(layout); }
inline bool hasLargeTile(GridLayout layout)
{
    return layout == GridLayout::OnePlusFive || layout == GridLayout::OnePlusSeven;
}

// Pixel areas of all tiles; tile 0 is the large one if there is one.
QList<QRect> tileAreas(GridLayout layout, const QRect &area);
