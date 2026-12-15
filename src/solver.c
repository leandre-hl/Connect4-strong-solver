#include "solver.h"
#include "game.h"
#include "move_ordering.h"
#include "transpositon_tables.h"

#include <stdint.h>
#include <stdlib.h>


solver* solver_new_shared(transposition_table* table) {
    solver* s = calloc(1, sizeof(*s));
    if (s == NULL) return NULL;

    for (int i = 0; i < NCOLS*NROWS; i++) {
        s->games[i] = malloc(sizeof(*s->games[i]));

        if (s->games[i] == NULL) {
            for (int j = 0; j < i; j++) {
                free(s->games[j]);
            }
            free(s);
            return NULL;
        }
    }

    s->table = table;
    s->owns_table = false;
    return s;
}

solver* solver_new(void) {
    transposition_table* table = malloc(sizeof(*table));
    if (table == NULL) return NULL;

    if (transposition_table_init(table)) {
        free(table);
        return NULL;
    }

    solver* s = solver_new_shared(table);
    if (s == NULL) {
        transposition_table_destroy(table);
        free(table);
        return NULL;
    }

    s->owns_table = true;
    return s;
}

void solver_free(solver* s) {
    if (s->owns_table) {
        transposition_table_destroy(s->table);
        free(s->table);
    }

    for (int i = 0; i < NCOLS*NROWS; i++) {
        free(s->games[i]);
    }
    free(s);
}

/* True if another worker has narrowed the score interval so that our probe is useless. */
static inline bool probe_is_obsolete(const solver* s) {
    if (s->ctrl == NULL) return false;
    return s->probe >= atomic_load_explicit(&s->ctrl->hi, memory_order_relaxed)
        || s->probe <  atomic_load_explicit(&s->ctrl->lo, memory_order_relaxed);
}

/* Perturbs the move ordering of a worker (deterministically, from the position) so that two
   workers searching the same probe do not follow exactly the same path. */
static inline void diversify_moves(const solver* s, uint64_t key, int* cols, int nb_moves) {
    if (s->variant == 0 || nb_moves < 2) return;

    uint64_t h = (key + (uint64_t)s->variant) * 0x9E3779B97F4A7C15ULL;
    if ((h >> 62) == 0) {   /* ~1 node out of 4: try the second best move first */
        int tmp = cols[0];
        cols[0] = cols[1];
        cols[1] = tmp;
    }
}

int alphabeta(solver* s, game* g, int alpha, int beta, bool weak) {
    s->node_count++;

    /* Parallel search: cheaply poll (every 1024 nodes) whether our probe is still useful */
    if (s->ctrl != NULL && (s->node_count & 1023) == 0 && probe_is_obsolete(s)) {
        s->aborted = true;
    }
    if (s->aborted) return 0;

    /* If game is a draw */
    if (g->nb_half_moves >= NCOLS*NROWS) {  
        return 0;
    }

    /* Check if the position has already been computed */
    uint64_t key = canonical_key_from_game(g);   /* a position and its mirror share their entry */
    bool is_lower_bound;
    int score = transposition_table_get(s->table, key, &is_lower_bound);
    if (score != TT_MISSING) {
        if (is_lower_bound) {   /* True score >= score */
            if (alpha < score) {
                alpha = score;
                if (alpha >= beta) return alpha;
            }
        }
        else {                  /* True score <= score */
            if (beta > score) {
                beta = score;
                if (alpha >= beta) return beta;
            }
        }
    }

    /* Check for direct winning moves */
    uint64_t winning_positions = compute_winning_positions(g);
    if (winning_positions != 0) {
        for (int col = 0; col < NCOLS; col++) {
            if (!is_valid_move(g, col)) continue;

            uint64_t move = g->mask + bottom_mask[col];

            if (winning_positions & move) {
                if (weak) {     /* Weak solver */
                    score = 1;
                }
                else {          /* Strong solver */
                    int nb_full_moves = (g->nb_half_moves)/2 + 1;
                    int max_moves = (NCOLS * NROWS + 1)/2;
                    int max_score = max_moves + 1;

                    score = max_score - nb_full_moves; 
                }
                
                return score;
            }
        }
    }

    /* Tighten alpha-beta bounds using theoretical score limits */
    int remaining = NCOLS * NROWS - g->nb_half_moves;
    int min_score = -(remaining / 2);
    int max_score = (remaining - 1) / 2;

    if (!weak) {
        if (alpha < min_score) {
            alpha = min_score;
            if (alpha >= beta)
                return alpha;
        }

        if (beta > max_score) {
            beta = max_score;
            if (alpha >= beta)
                return beta;
        }
    }
    
    uint64_t non_losing_moves = possible_non_losing_moves(g);
    
    /* No non losing move : the game is lost */
    if (non_losing_moves == 0) {
        if (weak) return -1;
        return min_score;
    }
    
    
    /* Else explore every non directly losing move */
    game* g_copy;
    
    int cols[NCOLS];
    int nb_moves = get_ordered_moves(g, non_losing_moves, cols);
    diversify_moves(s, key, cols, nb_moves);

    for(int i = 0; i < nb_moves; i++) {
        int col = cols[i];
        uint64_t move = g->mask + bottom_mask[col];

        if (!(non_losing_moves & move))
            continue;
        
        g_copy = s->games[g->nb_half_moves];
        drop_piece_and_copy(g, g_copy, col);
        
        score = - alphabeta(s, g_copy, -beta, -alpha, weak);
        if (s->aborted) return 0;   /* garbage result: do not use it, and never store it in the table */
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                /* Beta cutoff: the true score is at least alpha */
                transposition_table_put(s->table, key, alpha, true);
                return alpha;
            }
        }
    }

    /* Fail low: every move scored <= alpha, so alpha is an upper bound */
    transposition_table_put(s->table, key, alpha, false);
    return alpha;
}




int solver_solve(solver* s, game* g, bool weak) {
    s->node_count = 0;

    int min, max;
    if (weak) {     /* Weak solver */
        min = - 1;
        max  = + 1;
    }
    else {          /* Strong solver */
        min = - (NCOLS*NROWS - g->nb_half_moves) / 2;
        max = (NCOLS*NROWS + 1 - g->nb_half_moves) / 2;
    }

    /* Null window search */
    while (min < max) {
        int med = min + (max - min)/2;
        if (med <= 0 && min/2 < med)
            med = min/2;
        else if (med >= 0 && max/2 > med)
            med = max/2;

        int r = alphabeta(s, g, med, med + 1, weak);
        if (r <= med) {
            max = r;
        }
        else {
            min = r;
        }
    }

    return min;
}
