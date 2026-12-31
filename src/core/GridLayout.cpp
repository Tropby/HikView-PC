#include "core/GridLayout.h"

QList<QRect> tileAreas(GridLayout layout, const QRect &area)
{
    QList<QRect> cells;
    int columns = 1;
    if (hasLargeTile(layout)) {
        // The small ones are to the right of the large one and below it.
        columns = tileCount(layout) / 2;
        const int last = columns - 1;
        cells = {{0, 0, last, last}};
        for (int row = 0; row < last; ++row)
            cells.append({last, row, 1, 1});
        for (int column = 0; column < columns; ++column)
            cells.append({column, last, 1, 1});
    } else {
        while (columns * columns < tileCount(layout))
            ++columns;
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
