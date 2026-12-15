#ifndef SOLVER_H
#define SOLVER_H

#include <stdbool.h>
#include <stdatomic.h>

#include "game.h"
#include "transpositon_tables.h"

/* Interval [lo, hi] known to contain the score, shared by the threads of a parallel search
   (see parallel_solver.h). A null-window probe at `med` is obsolete once med < lo or med >= hi. */
typedef struct {
    _Atomic int lo;
    _Atomic int hi;
} search_bounds;

/* State of a solver. One instance is created per program run and reused for every
   position, so that the transposition table (added later) is allocated only once. */
typedef struct {
    unsigned long long node_count;  /* nodes explored by the last call to solver_solve() */
    game* games[NCOLS*NROWS];       /* game boards copies used to search a position at each depth */
    transposition_table* table;         /* transpositon table used to store scores already computed */
    bool owns_table;                    /* false for a worker whose table is shared with other solvers */

    /* Parallel search only (ctrl == NULL for a plain sequential solver) */
    const search_bounds* ctrl;      /* bounds shared with the other workers */
    int probe;                      /* null-window probe currently searched by this worker */
    int variant;                    /* != 0: slightly perturb move ordering to diversify duplicated probes */
    bool aborted;                   /* set when the current probe became obsolete; its result is garbage */
} solver;

solver* solver_new(void);
/* A solver using an existing table instead of owning one: it can search concurrently with other
   solvers sharing that table. The table must outlive the solver. */
solver* solver_new_shared(transposition_table* table);
void solver_free(solver* s);

/* Score of a NON FINAL position (no alignment on the board), from the point of view of the
   player to move, assuming both players play perfectly (blog part 2):
     - positive if the player to move wins: 22 - (number of stones he has played when he wins)
     - 0 for a draw
     - negative if he loses: (number of stones the winner has played) - 22
   Examples: "4455" -> 18, "44455554221" -> -15.

   weak == true: only the sign of the result matters (-1, 0 or +1 are enough).
   A strong solver may ignore this flag: its result is also a valid weak result.

   Must set node_count to 0 on entry, count every call of the recursive function
   (one node per call, including the ones that return immediately), and leave *g unchanged. */
int solver_solve(solver* s, game* g, bool weak);

/* Raw search used by solver_solve() and by the parallel workers. If s->aborted is set on return,
   the result must be discarded. */
int alphabeta(solver* s, game* g, int alpha, int beta, bool weak);

#endif
