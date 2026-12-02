#include "move_ordering.h"

/* Center-first move ordering */
static const int center_order[NCOLS] = {
    3, 2, 4, 1, 5, 0, 6
};

int get_ordered_moves(game* g, int moves[NCOLS]) {
    int count = 0;

    for (int i = 0; i < NCOLS; i++) {
        int col = center_order[i];

        if (is_valid_move(g, col)) {
            moves[count++] = col;
        }
    }

    return count;
}