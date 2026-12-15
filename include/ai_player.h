#ifndef AI_PLAYER_H
#define AI_PLAYER_H

#include <stdbool.h>

#include "game.h"

/* Computer opponent built on the solver (sequential, or multithreaded if nb_threads > 1). */
typedef struct ai_player ai_player;

ai_player* ai_player_new(int nb_threads);
void ai_player_free(ai_player* ai);

/*
 * Picks the best move for the player to move in g (not a final position; *g is unchanged).
 * Always uses the strong solver: scores[col] receives the exact score of playing col, from the
 * point of view of the player to move (same scale as solver_solve()), or AI_INVALID_MOVE if the
 * column is full. Ties are broken in favour of the central columns.
 * Warning: the first moves of a game can take minutes to solve.
 */
#define AI_INVALID_MOVE (-1000)
int ai_best_move(ai_player* ai, game* g, int scores[NCOLS]);

#endif
