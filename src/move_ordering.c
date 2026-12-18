#include "move_ordering.h"

/* Insertion sort step: at most 7 moves, so nothing beats it. A move only goes before the ones with
   a strictly lower score: equal scores keep the center-first order. */
static void insert_sorted(int col, int score, int cols[NCOLS], int scores[NCOLS], int count) {
    int i = count;
    while (i > 0 && score > scores[i - 1]) {
        scores[i] = scores[i - 1];
        cols[i] = cols[i - 1];
        i--;
    }
    cols[i] = col;
    scores[i] = score;
}

int get_ordered_moves(const game* g, uint64_t allowed, int cols[NCOLS]) {
    int scores[NCOLS];
    int count = 0;

    for (int i = 0; i < NCOLS; i++) {
        int col = center_column(i);
        uint64_t move = (g->mask + bottom_mask(col)) & ~g->mask;   /* cell where the stone lands */
        if (!(allowed & move)) continue;

        int score = __builtin_popcountll(winning_cells(g->position | move, g->mask));
        insert_sorted(col, score, cols, scores, count++);
    }
    return count;
}
