#ifndef MOVE_ORDERING_H
#define MOVE_ORDERING_H

#include "game.h"

/*
 * Writes into cols[] the moves of `allowed` (a bitboard of playable cells), best first, and returns
 * their number.
 *
 * A move is ranked by the number of threats it creates: free cells that would then complete an
 * alignment for us. Ties are broken by the center-first order. This cheap estimate is the main
 * reason alpha-beta cuts early: the first move searched is very often the best one.
 */
int get_ordered_moves(const game* g, uint64_t allowed, int cols[NCOLS]);

#endif
