#include "core/GridLayout.h"

QList<QRect> tileAreas(GridLayout layout, const QRect &area)
{
    int columns = 1;
    while (columns * columns < tileCount(layout))
        ++columns;
    if (layout == GridLayout::OnePlusSeven)
        columns = 4;

    QList<QRect> cells;
    if (layout == GridLayout::OnePlusSeven) {
        cells = {{0, 0, 3, 3}, {3, 0, 1, 1}, {3, 1, 1, 1}, {3, 2, 1, 1},
                 {0, 3, 1, 1}, {1, 3, 1, 1}, {2, 3, 1, 1}, {3, 3, 1, 1}};
    } else {
        for (int i = 0; i < tileCount(layout); ++i)
            cells.append({i % columns, i / columns, 1, 1});
    }

    // Computed from the edges, so that rounding leaves no gaps.
    const auto x = [&](int column) { return area.left() + area.width() * column / columns; };
    const auto y = [&](int row) { return area.top() + area.height() * row / columns; };
    for (QRect &cell : cells) {
        const QPoint topLeft(x(cell.x()), y(cell.y()));
        const QPoint end(x(cell.x() + cell.width()), y(cell.y() + cell.height()));
        cell = QRect(topLeft, QSize(end.x() - topLeft.x(), end.y() - topLeft.y()));
    }
    return cells;
}
