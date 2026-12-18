/*
 * Negamax search with alpha-beta pruning, following Pascal Pons' tutorial, plus a few additions.
 * In each node, in this order:
 *   1. opening book and transposition table: a known score or bound may end the node at once;
 *   2. immediate win, then the theoretical score limits narrow the window;
 *   3. only the moves that do not lose at once are kept (none: the node is lost);
 *   4. a symmetric position only explores half of its moves;
 *   5. enhanced transposition cutoffs: a child already known to be bad enough for the opponent
 *      cuts the node without any search;
 *   6. the moves are searched best first (move_ordering.h); in a parallel search, moves another
 *      thread is already searching are postponed (ABDADA, see parallel_solver.h).
 * The result is stored in the transposition table as a lower bound (beta cutoff) or an upper
 * bound (every move failed low). With null windows (beta = alpha + 1), an exact score is never
 * found in a single node: solver_solve() narrows the score with a series of null-window probes.
 */

#include "solver.h"

#include <stdlib.h>

#include "move_ordering.h"

solver* solver_new_shared(transposition_table* table) {
    solver* s = calloc(1, sizeof(*s));
    if (s == NULL) return NULL;
    s->table = table;
    return s;
}

solver* solver_new(void) {
    transposition_table* table = malloc(sizeof(*table));
    if (table == NULL || transposition_table_init(table) != 0) {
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
    if (s == NULL) return;
    if (s->owns_table) {
        transposition_table_destroy(s->table);
        free(s->table);
    }
    free(s);
}

/* Parallel search: a worker checks every POLL_MASK + 1 nodes whether its probe is still useful.
   Two relaxed loads of a cache line that rarely changes: cheap, and a short interval matters,
   because the probes of a medium position only last a few milliseconds. */
#define POLL_MASK 63

/* Enhanced transposition cutoffs are only tried in nodes with at most this number of stones:
   deeper, the subtrees are too cheap to pay for the table reads (tuned on the test sets). */
#define ETC_MAX_HALF_MOVE 34

/* log2 of the number of nodes explored since `start`: the cost of a search, kept in the table to
   decide which entries to keep. */
static inline int search_cost(const solver* s, unsigned long long start) {
    return 63 - __builtin_clzll(s->node_count - start + 1);
}

/* The score is known to be >= lower: raise alpha. True if the window becomes empty. */
static inline bool raise_alpha(int lower, int* alpha, int beta) {
    if (*alpha >= lower) return false;
    *alpha = lower;
    return *alpha >= beta;
}

/* The score is known to be <= upper: lower beta. True if the window becomes empty. */
static inline bool lower_beta(int upper, int alpha, int* beta) {
    if (*beta <= upper) return false;
    *beta = upper;
    return alpha >= *beta;
}

/* True if the position is in the opening book; its exact score is then in *score. */
static inline bool book_lookup(const solver* s, const game* g, uint64_t key, bool weak, int* score) {
    if (s->book == NULL || g->nb_half_moves > s->book->depth) return false;
    int v = opening_book_get_key(s->book, key);
    if (v == OPENING_BOOK_MISSING) return false;
    *score = weak ? (v > 0) - (v < 0) : v;
    return true;
}

/* Canonical key of the child after the move col, computed without building the child. */
static inline uint64_t child_key(const game* g, int col) {
    uint64_t child_mask = g->mask | (g->mask + bottom_mask(col));
    return canonical_key((g->position ^ g->mask) + child_mask + BOTTOM_MASK_ALL);
}

/* Enhanced transposition cutoff: a child whose score is known to be <= u gives us a move worth at
   least -u. If that already reaches beta, the node is cut without searching anything. */
static inline bool etc_cutoff(const solver* s, const uint64_t keys[], int nb_moves, int beta, int* score) {
    for (int i = 0; i < nb_moves; i++) {
        bool is_lower;
        int bound = transposition_table_get(s->table, keys[i], &is_lower);
        if (bound != TT_MISSING && !is_lower && -bound >= beta) {
            *score = -bound;
            return true;
        }
    }
    return false;
}

/* ---------------------------------------------------------------------------------------------
   Parallel search helpers (ABDADA)
   --------------------------------------------------------------------------------------------- */

/* True if another worker has narrowed the shared interval so that our probe is useless, or if the
   worker has used up its node budget. */
static inline bool probe_is_obsolete(const solver* s) {
    return s->node_count >= s->node_limit
        || s->probe >= atomic_load_explicit(&s->ctrl->hi, memory_order_relaxed)
        || s->probe <  atomic_load_explicit(&s->ctrl->lo, memory_order_relaxed);
}

/* Slot of a position in busy[]. The key is mixed first: its low bits only describe the first
   columns, so a plain mask would give a child the slot of its (busy) parent. */
static inline size_t busy_index(const search_bounds* ctrl, uint64_t key) {
    return (size_t)((key * 0x9E3779B97F4A7C15ULL) >> 32) & ctrl->busy_mask;
}

/* True if another thread has finished this node meanwhile (cutoff, or bound below alpha in the
   table): our remaining moves are then useless, and *score is the bound to return. */
static inline bool finished_elsewhere(const solver* s, uint64_t key, int alpha, int beta, int* score) {
    bool is_lower;
    int bound = transposition_table_get(s->table, key, &is_lower);
    if (bound == TT_MISSING || !(is_lower ? bound >= beta : bound <= alpha)) return false;
    *score = bound;
    return true;
}

/* Moves postponed because another thread was searching them, with their busy[] counters. */
typedef struct {
    int cols[NCOLS];
    _Atomic uint8_t* busy[NCOLS];
    int count;
} deferred_moves;

/* Removes and returns the first postponed move that nobody is searching any more (its result is
   probably in the table now). If all are still busy, takes the one with the fewest threads: that
   duplicates some work, but a thread never waits. */
static int take_deferred(deferred_moves* d, _Atomic uint8_t** busy) {
    int j = 0;
    unsigned fewest = UINT8_MAX + 1u;
    for (int k = 0; k < d->count; k++) {
        unsigned b = atomic_load_explicit(d->busy[k], memory_order_relaxed);
        if (b < fewest) {
            fewest = b;
            j = k;
            if (b == 0) break;
        }
    }

    int col = d->cols[j];
    *busy = d->busy[j];
    for (int k = j + 1; k < d->count; k++) {
        d->cols[k - 1] = d->cols[k];
        d->busy[k - 1] = d->busy[k];
    }
    d->count--;
    return col;
}

/* ---------------------------------------------------------------------------------------------
   Search
   --------------------------------------------------------------------------------------------- */

int alphabeta(solver* s, game* g, int alpha, int beta, bool weak) {
    s->node_count++;
    const unsigned long long start = s->node_count;
    const int n = g->nb_half_moves;

    if (s->ctrl != NULL && (s->node_count & POLL_MASK) == 0 && probe_is_obsolete(s)) s->aborted = true;
    if (s->aborted) return 0;

    if (n >= NB_CELLS) return 0;   /* full board: draw */

    /* 1. Known score or bound. A position and its mirror share their entries. */
    uint64_t raw_key = key_from_game(g);
    uint64_t mirrored_key = mirror_key(raw_key);
    uint64_t key = mirrored_key < raw_key ? mirrored_key : raw_key;

    int score;
    if (book_lookup(s, g, key, weak, &score)) return score;

    bool is_lower;
    int bound = transposition_table_get(s->table, key, &is_lower);
    if (bound != TT_MISSING && (is_lower ? raise_alpha(bound, &alpha, beta) : lower_beta(bound, alpha, &beta)))
        return bound;

    /* 2. Immediate win, then theoretical limits: we cannot lose before the opponent's next stone,
          nor win before our next-but-one stone (we cannot win with this one). */
    if (can_win_now(g)) return weak ? 1 : score_win_now(n);

    if (!weak) {
        if (raise_alpha(score_min(n), &alpha, beta)) return alpha;
        if (lower_beta(score_win_now(n + 2), alpha, &beta)) return beta;
    }

    /* 3. Moves that do not lose at once */
    uint64_t moves = non_losing_moves(g);
    if (moves == 0) return weak ? -1 : score_min(n);

    /* 4. Symmetric position (its own mirror): the move in column NCOLS-1-c has the same score as
          the move in column c, so only the central column and the ones on its left are searched. */
    if (raw_key == mirrored_key) moves &= (UINT64_C(1) << ((NCOLS / 2 + 1) * COL_BITS)) - 1;

    int cols[NCOLS];
    uint64_t keys[NCOLS];
    int nb_moves = get_ordered_moves(g, moves, cols);
    for (int i = 0; i < nb_moves; i++) keys[i] = child_key(g, cols[i]);

    /* Start loading the table entries of the children now: the RAM latency is then hidden behind
       the search of the first children. */
    for (int i = 0; i < nb_moves; i++) transposition_table_prefetch(s->table, keys[i]);

    /* 5. Enhanced transposition cutoffs (only in shallow nodes: the reads wait for the RAM, since
          the prefetch above has only just started) */
    if (n <= ETC_MAX_HALF_MOVE && etc_cutoff(s, keys, nb_moves, beta, &score)) {
        transposition_table_put(s->table, key, score, true, search_cost(s, start));
        return score;
    }

    /* 6. Search the moves. ABDADA (parallel search, shallow nodes only): a move another thread is
          already searching is postponed until the other moves are done; by then its result is
          often in the table. Below the root, the first move is never postponed (Young Brothers
          Wait: every thread searches the eldest brother before spreading over the others). At the
          root it can be, so that the threads spread over the root moves immediately. */
    const search_bounds* ctrl = s->ctrl;
    bool track = ctrl != NULL && n <= ctrl->busy_max_half_move;
    int first_deferrable = n == s->root_half_move ? 0 : 1;
    deferred_moves deferred = { .count = 0 };
    game* child = &s->children[n];

    for (int i = 0; i < nb_moves || deferred.count > 0; i++) {
        if (track && i > 0 && finished_elsewhere(s, key, alpha, beta, &score)) return score;

        int col;
        _Atomic uint8_t* busy = NULL;
        if (i < nb_moves) {
            col = cols[i];
            if (track) {
                busy = &ctrl->busy[busy_index(ctrl, keys[i])];
                if (i >= first_deferrable && atomic_load_explicit(busy, memory_order_relaxed) != 0) {
                    deferred.cols[deferred.count] = col;
                    deferred.busy[deferred.count++] = busy;
                    continue;
                }
            }
        }
        else {
            col = take_deferred(&deferred, &busy);
        }

        drop_piece_and_copy(g, child, col);
        if (busy != NULL) atomic_fetch_add_explicit(busy, 1, memory_order_relaxed);
        score = -alphabeta(s, child, -beta, -alpha, weak);
        if (busy != NULL) atomic_fetch_sub_explicit(busy, 1, memory_order_relaxed);

        if (s->aborted) return 0;   /* garbage: never use it, never store it in the table */
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {   /* beta cutoff: the score is at least alpha */
                transposition_table_put(s->table, key, alpha, true, search_cost(s, start));
                return alpha;
            }
        }
    }

    /* Every move failed low: alpha is an upper bound of the score */
    transposition_table_put(s->table, key, alpha, false, search_cost(s, start));
    return alpha;
}

int solver_solve(solver* s, game* g, bool weak) {
    s->node_count = 0;
    transposition_table_new_search(s->table);

    int lo = weak ? -1 : score_min(g->nb_half_moves);
    int hi = weak ? +1 : score_max(g->nb_half_moves);
    while (lo < hi) {
        int med = next_probe(lo, hi);
        int r = alphabeta(s, g, med, med + 1, weak);
        if (r <= med) hi = r;
        else lo = r;
    }
    return lo;
}

int solver_probe(solver* s, game* g, int t, bool weak) {
    s->node_count = 0;
    return alphabeta(s, g, t, t + 1, weak);
}
