#ifndef MOVE_ORDERING_H
#define MOVE_ORDERING_H

#include "game.h"

/* Returns the legal moves, ordered from potential best to worst.
   Returns the number of moves written into the array. */
int get_ordered_moves(game* g, uint64_t allowed_moves, int moves[NCOLS]);
uint64_t compute_winning_positions(game* g);
uint64_t possible_non_losing_moves(game* g);

#endif