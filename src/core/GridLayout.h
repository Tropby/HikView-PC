#pragma once

#include <QList>
#include <QRect>

// The numbers are stored in the settings file.
enum class GridLayout { Single = 1, Four = 4, Nine = 9, OnePlusSeven = 8, Sixteen = 16 };

inline constexpr int maxTiles = 16;

inline int tileCount(GridLayout layout) { return int(layout); }

// Pixel areas of all tiles; tile 0 is the large one in the 1+7 layout.
QList<QRect> tileAreas(GridLayout layout, const QRect &area);
