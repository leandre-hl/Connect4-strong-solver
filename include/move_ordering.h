#ifndef MOVE_ORDERING_H
#define MOVE_ORDERING_H

#include "game.h"

/* Returns the legal moves, ordered from potential best to worst.
   Returns the number of moves written into the array. */
int get_ordered_moves(game* g, int moves[NCOLS]);

#endif