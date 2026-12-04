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
