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

int ai_best_move(ai_player* ai, game* g, int scores[NCOLS]) {
    static const int center_order[NCOLS] = {3, 2, 4, 1, 5, 0, 6};

    for (int col = 0; col < NCOLS; col++) {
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
        else if (ai->par != NULL) {
            scores[col] = -parallel_solver_solve(ai->par, ai->child, false);
        }
        else {
            scores[col] = -solver_solve(ai->seq, ai->child, false);
        }
    }

    int best = -1;
    for (int i = 0; i < NCOLS; i++) {
        int col = center_order[i];
        if (scores[col] != AI_INVALID_MOVE && (best < 0 || scores[col] > scores[best])) best = col;
    }
    return best;
}
