#include "ai_player.h"

#include <stdlib.h>

#include "parallel_solver.h"
#include "solver.h"

struct ai_player {
    solver* seq;               /* used when nb_threads == 1 */
    parallel_solver* par;      /* used when nb_threads > 1 */
    game* child;
};

ai_player* ai_player_new(int nb_threads) {
    ai_player* ai = calloc(1, sizeof(*ai));
    if (ai == NULL) return NULL;

    ai->child = malloc(sizeof(*ai->child));
    if (nb_threads > 1) ai->par = parallel_solver_new(nb_threads);
    else ai->seq = solver_new();

    if (ai->child == NULL || (ai->par == NULL && ai->seq == NULL)) {
        ai_player_free(ai);
        return NULL;
    }
    return ai;
}

void ai_player_free(ai_player* ai) {
    if (ai == NULL) return;
    if (ai->seq != NULL) solver_free(ai->seq);
    parallel_solver_free(ai->par);
    free(ai->child);
    free(ai);
}

/* Exact score of the child position, from the point of view of the opponent (the player to move
   in it). */
static int solve(ai_player* ai, game* child) {
    if (ai->par != NULL) return parallel_solver_solve(ai->par, child, false);
    return solver_solve(ai->seq, child, false);
}

/* One null-window search on the child at t (see solver_probe()). */
static int probe(ai_player* ai, game* child, int t) {
    if (ai->par != NULL) return parallel_solver_probe(ai->par, child, t);
    return solver_probe(ai->seq, child, t);
}

int ai_best_move(ai_player* ai, game* g, bool all_exact, int scores[NCOLS], bool exact[NCOLS]) {
    /* Central columns first: the first candidate is usually the best move, so the others only
       need a cheap test. This order also breaks ties (a later move must be strictly better). */
    static const int center_order[NCOLS] = {3, 2, 4, 1, 5, 0, 6};
    int best = -1;

    /* Symmetric position (e.g. the empty board): the move in column NCOLS-1-c has the same score
       as the move in column c. In center_order, the left column always comes before its mirror,
       so its score is already known. (alphabeta() applies the same rule in every node of the
       search.) */
    uint64_t key = key_from_game(g);
    bool symmetric = mirror_key(key) == key;

    for (int i = 0; i < NCOLS; i++) {
        int col = center_order[i];
        exact[col] = true;

        if (symmetric && col > NCOLS / 2) {
            scores[col] = scores[NCOLS - 1 - col];
            exact[col] = exact[NCOLS - 1 - col];
            continue;   /* same score as its mirror, already considered: cannot be strictly better */
        }

        if (!is_valid_move(g, col)) {
            scores[col] = AI_INVALID_MOVE;
            continue;
        }

        drop_piece_and_copy(g, ai->child, col);

        if (has_won(ai->child)) {
            /* immediate win: same formula as the solver (22 - stones played by the winner) */
            scores[col] = (NCOLS * NROWS + 1) / 2 + 1 - (g->nb_half_moves / 2 + 1);
        }
        else if (ai->child->nb_half_moves >= NCOLS * NROWS) {
            scores[col] = 0;   /* the move fills the board: draw */
        }
        else if (all_exact || best < 0) {
            scores[col] = -solve(ai, ai->child);
        }
        else {
            /* Does col beat the best score b ?  score(col) = -score(child) > b  <=>  score(child) <= -b - 1.
               One probe at t = -b - 1 on the child answers it. */
            int t = -scores[best] - 1;
            int r = probe(ai, ai->child, t);
            if (r <= t) {
                scores[col] = -solve(ai, ai->child);   /* better: its exact score is needed */
            }
            else {
                scores[col] = -r;                      /* not better: score(col) <= -r <= b */
                exact[col] = false;
            }
        }

        if (best < 0 || scores[col] > scores[best]) best = col;
    }
    return best;
}
