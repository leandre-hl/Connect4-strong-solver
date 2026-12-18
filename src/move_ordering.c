#include "move_ordering.h"
#include <stdint.h>

/* Center-first move ordering (breaks the ties of the threat count) */
static const int center_order[NCOLS] = {
    3, 2, 4, 1, 5, 0, 6
};

static void insert_in_sorted(int col, int score, int cols[NCOLS], int scores[NCOLS], int count) {
    int i = count;
    while (i>0 && score > scores[i-1]) {
        scores[i] = scores[i - 1];
        cols[i] = cols[i - 1];
        i--;
    }

    cols[i] = col;
    scores[i] = score;
}

int get_ordered_moves(game* g, uint64_t allowed_moves, int cols[NCOLS]) {
    int count = 0;
    int scores[NCOLS];
    const uint64_t position = g->position, mask = g->mask;

    for (int i = 0; i < NCOLS; i++) {
        int col = center_order[i];
        uint64_t move = (mask + bottom_mask[col]) & ~mask;

        if (allowed_moves & move) {
            /* Score of a move: number of threats (winning free cells) it gives us. Computed on
               local copies of the bitboards, without writing into *g. */
            int score = __builtin_popcountll(winning_cells(position | move, mask));
            insert_in_sorted(col, score, cols, scores, count);
            count++;
        }
    }

    return count;
}
