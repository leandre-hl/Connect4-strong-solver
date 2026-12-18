#ifndef AI_PLAYER_H
#define AI_PLAYER_H

#include <stdbool.h>

#include "game.h"

/* Computer opponent built on the solver. It plays the best score, ties broken in favour of the
   central columns. */
typedef struct ai_player ai_player;

typedef struct {
    int nb_threads;   /* 1: sequential solver, more: parallel solver */
    bool use_book;    /* load the opening book OPENING_BOOK_DEFAULT_PATH if it exists */
    bool weak;        /* weak solver: scores are only -1 (loss), 0 (draw) or +1 (win). Much
                         faster, but the AI no longer tells a quick win from a slow one, nor
                         plays the longest resistance when it loses */
} ai_config;

/* Returns NULL on allocation failure. */
ai_player* ai_player_new(const ai_config* config);
void ai_player_free(ai_player* ai);

/* Depth of the opening book in use, or -1 if there is none. */
int ai_player_book_depth(const ai_player* ai);

#define AI_INVALID_MOVE (-1000)   /* score of a full column */

/*
 * Returns the best move in g (not a final position, left unchanged), and the score of every move
 * in scores[] (point of view of the player to move, see solver.h; -1, 0 or +1 in weak mode).
 *
 * all_exact == false (fast): only the best move is solved exactly. The first candidate (central
 * columns first) is solved; every other move is only tested by one null-window search "does it
 * beat the best score so far ?", and solved exactly only if it does. A move that does not beat it
 * gets an UPPER BOUND in scores[col], and exact[col] == false. This is 1.5 to 10 times faster.
 * all_exact == true: every move is solved exactly.
 */
int ai_best_move(ai_player* ai, const game* g, bool all_exact, int scores[NCOLS], bool exact[NCOLS]);

#endif
