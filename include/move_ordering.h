#ifndef MOVE_ORDERING_H
#define MOVE_ORDERING_H

#include "game.h"

/* Returns the legal moves, ordered from potential best to worst.
   Returns the number of moves written into the array. */
int get_ordered_moves(game* g, uint64_t allowed_moves, int moves[NCOLS]);

/* The functions below are pure bitboard arithmetic, called in every node: they are defined here
   so that the compiler can inline them in the search. */

/* Free cells that would complete an alignment of 4 for the stones of `position`. */
static inline uint64_t winning_cells(uint64_t position, uint64_t mask) {
    // vertical
    uint64_t r = (position << 1) & (position << 2) & (position << 3);

    // horizontal
    uint64_t p = (position << (NROWS + 1)) & (position << 2 * (NROWS + 1));
    r |= p & (position << 3 * (NROWS + 1));
    r |= p & (position >> (NROWS + 1));
    p = (position >> (NROWS + 1)) & (position >> 2 * (NROWS + 1));
    r |= p & (position << (NROWS + 1));
    r |= p & (position >> 3 * (NROWS + 1));

    // diagonal 1
    p = (position << NROWS) & (position << 2 * NROWS);
    r |= p & (position << 3 * NROWS);
    r |= p & (position >> NROWS);
    p = (position >> NROWS) & (position >> 2 * NROWS);
    r |= p & (position << NROWS);
    r |= p & (position >> 3 * NROWS);

    // diagonal 2
    p = (position << (NROWS + 2)) & (position << 2 * (NROWS + 2));
    r |= p & (position << 3 * (NROWS + 2));
    r |= p & (position >> (NROWS + 2));
    p = (position >> (NROWS + 2)) & (position >> 2 * (NROWS + 2));
    r |= p & (position << (NROWS + 2));
    r |= p & (position >> 3 * (NROWS + 2));

    return r & (board_mask ^ mask);
}

/* Free cells where the player to move would complete an alignment. */
static inline uint64_t compute_winning_positions(const game* g) {
    return winning_cells(g->position, g->mask);
}

/* Cells where the next stone of each non-full column would land. */
static inline uint64_t possible(const game* g) {
    return (g->mask + bottom_mask_all) & board_mask;
}

/* Moves that do not let the opponent win immediately (0 if every move loses). */
static inline uint64_t possible_non_losing_moves(const game* g) {
    uint64_t possible_mask = possible(g);
    uint64_t opponent_win = winning_cells(g->position ^ g->mask, g->mask);
    uint64_t forced_moves = possible_mask & opponent_win;
    if (forced_moves) {
        if (forced_moves & (forced_moves - 1)) { /* Opponent has more than one forced move */
            return 0;
        }
        possible_mask = forced_moves;
    }
    return possible_mask & ~(opponent_win >> 1); /* Avoid to play below an opponent winning spot */
}

#endif
