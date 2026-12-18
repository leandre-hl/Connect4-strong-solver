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
 * Always uses the strong solver. Scores are from the point of view of the player to move (same
 * scale as solver_solve()); scores[col] is AI_INVALID_MOVE if the column is full.
 *
 * all_exact == false (fast): only the best move is solved exactly. The first candidate (central
 * columns first) is solved; every other move is only tested with one null-window search "does it
 * beat the best score so far ?", and solved exactly only if it does. For a move that does not
 * beat it, scores[col] is an UPPER BOUND (the true score is <= scores[col]) and exact[col] is false.
 * all_exact == true: every move is solved exactly (slower), and exact[] is all true.
 *
 * Either way the chosen move is the same: the best score, ties broken in favour of the central
 * columns. Warning: the first moves of a game can take minutes to solve.
 */
#define AI_INVALID_MOVE (-1000)
int ai_best_move(ai_player* ai, game* g, bool all_exact, int scores[NCOLS], bool exact[NCOLS]);

#endif
