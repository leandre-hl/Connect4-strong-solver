#include "ai_player.h"

#include <stdlib.h>

#include "opening_book.h"
#include "parallel_solver.h"
#include "solver.h"

struct ai_player {
    solver* seq;               /* used when nb_threads == 1 */
    parallel_solver* par;      /* used when nb_threads > 1 */
    opening_book* book;        /* NULL if there is no book (file missing, or not wanted) */
    bool weak;                 /* fixed for the whole game: the transposition table must not mix
                                  bounds of weak and strong scores */
};

ai_player* ai_player_new(const ai_config* config) {
    ai_player* ai = calloc(1, sizeof(*ai));
    if (ai == NULL) return NULL;

    ai->weak = config->weak;
    if (config->nb_threads > 1) ai->par = parallel_solver_new(config->nb_threads);
    else ai->seq = solver_new();
    if (ai->par == NULL && ai->seq == NULL) {
        free(ai);
        return NULL;
    }

    /* Optional: without a book, the first moves are only slower */
    if (config->use_book) ai->book = opening_book_load(OPENING_BOOK_DEFAULT_PATH);
    if (ai->par != NULL) parallel_solver_set_book(ai->par, ai->book);
    else ai->seq->book = ai->book;
    return ai;
}

void ai_player_free(ai_player* ai) {
    if (ai == NULL) return;
    solver_free(ai->seq);
    parallel_solver_free(ai->par);
    opening_book_free(ai->book);
    free(ai);
}

int ai_player_book_depth(const ai_player* ai) {
    return ai->book != NULL ? ai->book->depth : -1;
}

/* Exact score of a position (point of view of its player to move). */
static int solve(ai_player* ai, game* g) {
    if (ai->par != NULL) return parallel_solver_solve(ai->par, g, ai->weak);
    return solver_solve(ai->seq, g, ai->weak);
}

/* One null-window search at t (see solver_probe()). */
static int probe(ai_player* ai, game* g, int t) {
    if (ai->par != NULL) return parallel_solver_probe(ai->par, g, t, ai->weak);
    return solver_probe(ai->seq, g, t, ai->weak);
}

static inline int sign(int x) { return (x > 0) - (x < 0); }

/* Score of the valid move col in g. If must_beat is not NULL, an exact score is only needed when
   the move scores more than *must_beat; otherwise an upper bound is returned and *exact is set to
   false. */
static int score_move(ai_player* ai, const game* g, int col, const int* must_beat, bool* exact) {
    game child;
    drop_piece_and_copy(g, &child, col);
    *exact = true;

    if (has_won(&child)) return ai->weak ? 1 : score_win_now(g->nb_half_moves);
    if (child.nb_half_moves >= NB_CELLS) return 0;   /* the move fills the board: draw */

    int book_score = opening_book_get(ai->book, &child);
    if (book_score != OPENING_BOOK_MISSING) return ai->weak ? -sign(book_score) : -book_score;

    if (must_beat == NULL) return -solve(ai, &child);
    if (ai->weak && *must_beat >= 1) {   /* nothing beats a win: +1 is a trivial upper bound */
        *exact = false;
        return 1;
    }

    /* score(col) = -score(child) > b  <=>  score(child) <= -b - 1: one probe at t = -b - 1 */
    int t = -*must_beat - 1;
    int r = probe(ai, &child, t);
    if (r <= t) return -solve(ai, &child);   /* better: its exact score is needed */
    *exact = false;
    return -r;                               /* not better: score(col) <= -r <= b */
}

int ai_best_move(ai_player* ai, const game* g, bool all_exact, int scores[NCOLS], bool exact[NCOLS]) {
    /* Symmetric position (e.g. the empty board): the move in column NCOLS-1-c has the same score as
       the move in column c, which comes first in the center-first order. */
    uint64_t key = key_from_game(g);
    bool symmetric = mirror_key(key) == key;
    int best = -1;

    /* Center-first order: the first candidate is usually the best move, so the others only need a
       cheap test. It also breaks ties: a later move must be strictly better. */
    for (int i = 0; i < NCOLS; i++) {
        int col = center_column(i);
        exact[col] = true;

        if (symmetric && col > NCOLS / 2) {
            scores[col] = scores[NCOLS - 1 - col];
            exact[col] = exact[NCOLS - 1 - col];
        }
        else if (!is_valid_move(g, col)) {
            scores[col] = AI_INVALID_MOVE;
        }
        else {
            bool cheap = !all_exact && best >= 0;
            scores[col] = score_move(ai, g, col, cheap ? &scores[best] : NULL, &exact[col]);
            if (best < 0 || scores[col] > scores[best]) best = col;
        }
    }
    return best;
}
