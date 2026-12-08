#ifndef COMBO_CROSSOVER_FORM_GRID_H
#define COMBO_CROSSOVER_FORM_GRID_H

// Stable form order: Link, Mario, Pikachu, then Banjo below Link. Column zero is the passive equipment column.
enum { CROSSOVER_FORM_GRID_COLUMNS = 3 };

static inline int CrossoverFormGrid_Row(int form) {
    return form / CROSSOVER_FORM_GRID_COLUMNS;
}

static inline int CrossoverFormGrid_Column(int form) {
    return form % CROSSOVER_FORM_GRID_COLUMNS + 1;
}

static inline int CrossoverFormGrid_RowEnd(int row, int count) {
    const int end = (row + 1) * CROSSOVER_FORM_GRID_COLUMNS;
    return end < count ? end : count;
}

static inline int CrossoverFormGrid_Move(int form, int count, int dx, int dy) {
    const int row = CrossoverFormGrid_Row(form) + dy;
    const int column = CrossoverFormGrid_Column(form) + dx;
    const int rowStart = row * CROSSOVER_FORM_GRID_COLUMNS;
    if (row < 0 || rowStart >= count || column < 1 || column > CROSSOVER_FORM_GRID_COLUMNS) {
        return form;
    }

    const int target = rowStart + column - 1;
    const int end = CrossoverFormGrid_RowEnd(row, count);
    if (target < end) {
        return target;
    }
    // A vertical move into a short row lands on its last available form.
    return dy != 0 ? end - 1 : form;
}

#endif
