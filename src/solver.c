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

/* Slot of a position in the busy[] table. The key must be mixed: its low bits only describe the
   first columns, so a plain mask would give a child the slot of its (busy) parent. */
static inline size_t busy_index(const search_bounds* c, game* g) {
    return (size_t)((canonical_key_from_game(g) * 0x9E3779B97F4A7C15ULL) >> 32) & c->busy_mask;
}

/* True if another worker has narrowed the score interval so that our probe is useless, or if the
   worker has used up its node budget. */
static inline bool probe_is_obsolete(const solver* s) {
    if (s->ctrl == NULL) return false;
    return s->node_count >= s->node_limit
        || s->probe >= atomic_load_explicit(&s->ctrl->hi, memory_order_relaxed)
        || s->probe <  atomic_load_explicit(&s->ctrl->lo, memory_order_relaxed);
}

/* Parallel search: a worker checks every POLL_MASK + 1 nodes whether its probe is still useful.
   Two relaxed loads of a line that rarely changes: cheap, and a short interval matters, because the
   probes of a medium position last only a few milliseconds. */
#define POLL_MASK 63

/* Enhanced transposition cutoffs (see alphabeta()) are only tried in nodes with at most this
   number of stones (tuned on the test sets and on opening positions) */
#define ETC_MAX_HALF_MOVE 34

/* log2 of the number of nodes explored since `start`: the cost of a search, kept in the table */
static inline int search_cost(const solver* s, unsigned long long start) {
    return 63 - __builtin_clzll(s->node_count - start + 1);
}

int alphabeta(solver* s, game* g, int alpha, int beta, bool weak) {
    s->node_count++;
    const unsigned long long start = s->node_count;

    /* Parallel search: cheaply poll whether our probe is still useful */
    if (s->ctrl != NULL && (s->node_count & POLL_MASK) == 0 && probe_is_obsolete(s)) {
        s->aborted = true;
    }
    if (s->aborted) return 0;

    /* If game is a draw */
    if (g->nb_half_moves >= NCOLS*NROWS) {  
        return 0;
    }

    /* Check if the position has already been computed */
    uint64_t raw_key = key_from_game(g);
    uint64_t mirrored_key = mirror_key(raw_key);
    uint64_t key = mirrored_key < raw_key ? mirrored_key : raw_key;   /* a position and its mirror share their entry */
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

    /* Direct winning move: one of the cells where a stone can be played completes an alignment */
    if (compute_winning_positions(g) & possible(g)) {
        if (weak) return 1;
        /* Strong solver: 22 - number of stones the winner has played when he wins */
        return (NCOLS * NROWS + 1) / 2 + 1 - (g->nb_half_moves / 2 + 1);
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
    
    
    /* Symmetric position (its own mirror): the move in column NCOLS-1-c leads to the mirror of
       the position after the move in column c, so it has the same score: only the central
       column and the columns on its left are explored. Free test: both keys are already known.
       (The gain is tiny: the mirror move would hit the table entry of its twin anyway.) */
    if (raw_key == mirrored_key)
        non_losing_moves &= (UINT64_C(1) << ((NCOLS / 2 + 1) * (NROWS + 1))) - 1;

    /* Else explore every non directly losing move */
    game* g_copy;
    
    int cols[NCOLS];
    int nb_moves = get_ordered_moves(g, non_losing_moves, cols);

    /* Canonical keys of the children */
    uint64_t child_keys[NCOLS];
    for (int i = 0; i < nb_moves; i++) {
        uint64_t child_mask = g->mask | (g->mask + bottom_mask[cols[i]]);
        uint64_t child_key = (g->position ^ g->mask) + child_mask + bottom_mask_all;
        uint64_t mirrored = mirror_key(child_key);
        child_keys[i] = mirrored < child_key ? mirrored : child_key;
    }

    /* Start loading the table entries of the children now: the RAM latency is then hidden
       behind the search of the first children. */
    for (int i = 0; i < nb_moves; i++) transposition_table_prefetch(s->table, child_keys[i]);

    /* Enhanced Transposition Cutoff: a child whose score is known to be <= u gives us a move worth
       >= -u. If that already reaches beta, the node is cut without searching anything.
       The reads wait for the RAM (the prefetch above has just started), so it is only done in
       nodes with at most ETC_MAX_HALF_MOVE stones; deeper, the subtrees are too cheap to pay off. */
    if (g->nb_half_moves <= ETC_MAX_HALF_MOVE) {
        for (int i = 0; i < nb_moves; i++) {
            bool child_lower;
            int child_bound = transposition_table_get(s->table, child_keys[i], &child_lower);
            if (child_bound != TT_MISSING && !child_lower && -child_bound >= beta) {
                transposition_table_put(s->table, key, -child_bound, true, search_cost(s, start));
                return -child_bound;
            }
        }
    }

    /* ABDADA (parallel search only): in shallow nodes, a move whose position another thread is
       already searching is postponed until the other moves are done; by then its result is often
       in the table. Below the root, the first move is never postponed (Young Brothers Wait: every
       thread searches the eldest brother before spreading over the others). At the root, it can
       be postponed too, so that the threads spread over the root moves immediately. */
    const search_bounds* ctrl = s->ctrl;
    bool track = ctrl != NULL && g->nb_half_moves <= ctrl->busy_max_half_move;
    int first_exempt = g->nb_half_moves == s->root_half_move ? 0 : 1;
    int deferred[NCOLS];
    _Atomic uint8_t* deferred_busy[NCOLS];
    int nb_deferred = 0;

    for (int i = 0; i < nb_moves || nb_deferred > 0; i++) {
        int col;
        _Atomic uint8_t* busy = NULL;

        /* Another thread may have finished this node meanwhile (cutoff or exact bound in the
           table): then our remaining moves are useless. */
        if (track && i > 0) {
            score = transposition_table_get(s->table, key, &is_lower_bound);
            if (score != TT_MISSING && (is_lower_bound ? score >= beta : score <= alpha))
                return score;
        }

        if (i < nb_moves) {
            col = cols[i];
            if (!(non_losing_moves & (g->mask + bottom_mask[col])))
                continue;
            if (track) {
                g_copy = s->games[g->nb_half_moves];
                drop_piece_and_copy(g, g_copy, col);
                busy = &ctrl->busy[busy_index(ctrl, g_copy)];
                if (i >= first_exempt && atomic_load_explicit(busy, memory_order_relaxed) != 0) {
                    deferred[nb_deferred] = col;
                    deferred_busy[nb_deferred++] = busy;
                    continue;
                }
            }
        }
        else {
            /* Second pass: take the first postponed move that nobody is searching any more (its
               result is probably in the table now); if all are still busy, help the one with the
               fewest threads, which duplicates some work but never waits. */
            int j = 0;
            unsigned best = UINT8_MAX + 1u;
            for (int k = 0; k < nb_deferred; k++) {
                unsigned b = atomic_load_explicit(deferred_busy[k], memory_order_relaxed);
                if (b < best) { best = b; j = k; if (b == 0) break; }
            }
            col = deferred[j];
            busy = deferred_busy[j];
            for (int k = j + 1; k < nb_deferred; k++) {
                deferred[k - 1] = deferred[k];
                deferred_busy[k - 1] = deferred_busy[k];
            }
            nb_deferred--;
        }

        g_copy = s->games[g->nb_half_moves];
        drop_piece_and_copy(g, g_copy, col);

        if (busy != NULL) atomic_fetch_add_explicit(busy, 1, memory_order_relaxed);
        score = - alphabeta(s, g_copy, -beta, -alpha, weak);
        if (busy != NULL) atomic_fetch_sub_explicit(busy, 1, memory_order_relaxed);

        if (s->aborted) return 0;   /* garbage result: do not use it, and never store it in the table */
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                /* Beta cutoff: the true score is at least alpha */
                transposition_table_put(s->table, key, alpha, true, search_cost(s, start));
                return alpha;
            }
        }
    }

    /* Fail low: every move scored <= alpha, so alpha is an upper bound */
    transposition_table_put(s->table, key, alpha, false, search_cost(s, start));
    return alpha;
}




int solver_solve(solver* s, game* g, bool weak) {
    s->node_count = 0;
    transposition_table_new_search(s->table);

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

int solver_probe(solver* s, game* g, int t) {
    s->node_count = 0;
    return alphabeta(s, g, t, t + 1, false);
}
