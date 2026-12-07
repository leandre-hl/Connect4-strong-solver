#include "move_ordering.h"
#include <stdint.h>

/* Center-first move ordering */
static const int center_order[NCOLS] = {
    3, 2, 4, 1, 5, 0, 6
};

/* Counts number of bit set to one in a 64bits integer */
int population_count(uint64_t m) {
    int c = 0;
    for (c=0; m; c++) m &= m-1;
    return c;
}

int move_score(game* g, uint64_t move) {
    g->position ^= move;
    int score = population_count(compute_winning_positions(g));
    g->position ^= move;

    return score;
}


void insert_in_sorted(int col, int score, int cols[NCOLS], int scores[NCOLS], int count) {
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

    for (int i = 0; i < NCOLS; i++) {
        int col = center_order[i];
        uint64_t move = (g->mask + bottom_mask[col]) & ~g->mask;

        if (allowed_moves & move) {
            insert_in_sorted(col, move_score(g, move), cols, scores, count);
            count++;
        }
    }

    return count;
}




/* return a bitmap of all the winning free spots making an alignment */
uint64_t compute_winning_positions(game* g) {
    // vertical;
    uint64_t r = (g->position << 1) & (g->position << 2) & (g->position << 3);

    //horizontal
    uint64_t p = (g->position << (NROWS + 1)) & (g->position << 2 * (NROWS + 1));
    r |= p & (g->position << 3 * (NROWS + 1));
    r |= p & (g->position >> (NROWS + 1));
    p = (g->position >> (NROWS + 1)) & (g->position >> 2 * (NROWS + 1));
    r |= p & (g->position << (NROWS + 1));
    r |= p & (g->position >> 3 * (NROWS + 1));

    //diagonal 1
    p = (g->position << NROWS) & (g->position << 2 * NROWS);
    r |= p & (g->position << 3 * NROWS);
    r |= p & (g->position >> NROWS);
    p = (g->position >> NROWS) & (g->position >> 2 * NROWS);
    r |= p & (g->position << NROWS);
    r |= p & (g->position >> 3 * NROWS);

    //diagonal 2
    p = (g->position << (NROWS + 2)) & (g->position << 2 * (NROWS + 2));
    r |= p & (g->position << 3 * (NROWS + 2));
    r |= p & (g->position >> (NROWS + 2));
    p = (g->position >> (NROWS + 2)) & (g->position >> 2 * (NROWS + 2));
    r |= p & (g->position << (NROWS + 2));
    r |= p & (g->position >> 3 * (NROWS + 2));

    return r & (board_mask ^ g->mask);
}

uint64_t compute_losing_positons(game* g) {
    g->position ^= g->mask;
    uint64_t res = compute_winning_positions(g);
    g->position ^= g->mask;
    
    return res;
}

uint64_t possible(game* g) {
    return (g->mask + bottom_mask_all) & board_mask;
}

uint64_t possible_non_losing_moves(game* g) {
    uint64_t possible_mask = possible(g);
    uint64_t opponent_win = compute_losing_positons(g);
    uint64_t forced_moves = possible_mask & opponent_win;
    if (forced_moves) {
        if (forced_moves & (forced_moves - 1)) { /* Opponent has more than one forced move */
            return 0;
        }
        possible_mask = forced_moves;
    }
    return possible_mask & ~(opponent_win >> 1); /* Avoid to play below an opponent winning spot */
}
