#ifndef SOLVER_H
#define SOLVER_H

#include <stdatomic.h>
#include <stdbool.h>

#include "game.h"
#include "opening_book.h"
#include "transposition_table.h"

/*
 * Score of a non final position, from the point of view of the player to move, if both players
 * play perfectly (Pascal Pons' convention):
 *   - positive if he wins: 22 - (number of stones he has played when he wins), so a quicker win
 *     scores more;
 *   - 0 for a draw;
 *   - negative if he loses: (number of stones the winner has played) - 22.
 * Examples: "4455" -> 18, "44455554221" -> -15.
 */

/* Score of the player to move if he wins with the stone he is about to play. Every other score
   of the position is derived from it: winning later scores less, and losing at best means the
   opponent wins with his next stone. */
static inline int score_win_now(int nb_half_moves) {
    return (NB_CELLS + 1 - nb_half_moves) / 2;
}

static inline int score_min(int nb_half_moves) { return -score_win_now(nb_half_moves + 1); }
static inline int score_max(int nb_half_moves) { return score_win_now(nb_half_moves); }

/*
 * Next null-window probe to narrow the interval [lo, hi] known to contain the score. Instead of the
 * plain middle, the bound on the side of the middle is halved (e.g. [-21, 22] -> probe at -10):
 * true scores are usually close to 0, so such a probe lies far from the score, where alpha-beta
 * proves it very quickly, and the interval still shrinks geometrically towards 0.
 */
static inline int next_probe(int lo, int hi) {
    int med = lo + (hi - lo) / 2;
    if (med <= 0 && lo / 2 < med) med = lo / 2;
    else if (med >= 0 && hi / 2 > med) med = hi / 2;
    return med;
}

/* Interval [lo, hi] known to contain the score, shared by the threads of a parallel search
   (see parallel_solver.h). A null-window probe at `med` is obsolete once med < lo or med >= hi. */
typedef struct {
    _Atomic int lo;
    _Atomic int hi;

    /* ABDADA: busy[hash(position)] counts the threads currently searching that position, so that a
       thread can postpone a move another thread is already exploring. */
    _Atomic uint8_t* busy;
    uint64_t busy_mask;             /* size of busy[] minus one (a power of two) */
    int busy_max_half_move;         /* busy[] is only used in nodes with at most this number of stones:
                                       deeper, subtrees are too small to be worth the shared access */
} search_bounds;

/* State of a search. Created once and reused for every position: the transposition table is
   allocated only once, and its entries keep helping from one position to the next. */
typedef struct {
    transposition_table* table;
    bool owns_table;                /* false for a worker whose table is shared with other solvers */
    const opening_book* book;       /* exact scores of the first positions, or NULL (not owned) */
    unsigned long long node_count;  /* nodes explored by the last search */
    game children[NB_CELLS];        /* children[d]: child being searched at depth d (no allocation
                                       during the search) */

    /* Parallel search only (ctrl == NULL for a sequential solver) */
    const search_bounds* ctrl;      /* interval shared with the other workers */
    int root_half_move;             /* number of stones of the root position */
    int probe;                      /* null-window probe this worker is searching */
    unsigned long long node_limit;  /* the search aborts once node_count reaches this value */
    bool aborted;                   /* set when the probe became obsolete: its result is garbage */
} solver;

/* Returns NULL on allocation failure. */
solver* solver_new(void);
/* A solver using an existing table: several of them can search concurrently with the same table,
   which must outlive them. */
solver* solver_new_shared(transposition_table* table);
void solver_free(solver* s);

/*
 * Score of a non final position *g (left unchanged). Sets s->node_count.
 * weak == true: only the result matters (-1 loss, 0 draw, +1 win), which is much faster.
 */
int solver_solve(solver* s, game* g, bool weak);

/*
 * One null-window search: is the score of *g greater than t ? Returns r with
 *   r <= t  =>  score <= r,     r > t  =>  score >= r.
 * Much cheaper than solver_solve() when only the comparison matters. Sets s->node_count.
 * weak == true: same question on the weak score (-1, 0 or +1).
 */
int solver_probe(solver* s, game* g, int t, bool weak);

/* The recursive search behind both functions above, also run by the parallel workers. Fail-soft:
   the result can lie outside [alpha, beta]. If s->aborted is set on return, discard the result. */
int alphabeta(solver* s, game* g, int alpha, int beta, bool weak);

#endif
