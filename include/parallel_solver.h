#ifndef PARALLEL_SOLVER_H
#define PARALLEL_SOLVER_H

#include <stdbool.h>

#include "game.h"

/*
 * Multithreaded solver.
 *
 * Strategy: the sequential solver finds the score with a series of null-window searches
 * ("is the score > med ?") that narrow an interval [lo, hi]. Here the threads cooperate on two levels:
 *
 *  1. They share the interval. Each thread probes a DIFFERENT value of it (the interval is cut
 *     into equal buckets, thread 0 keeping the usual zero-biased median). As soon as one probe
 *     finishes, it tightens the shared interval, and the threads whose probe became useless
 *     abort immediately and pick a new one in the smaller interval.
 *  2. They share ONE lock-free transposition table. Even a probe that gets aborted (or that
 *     is not the one that decides the answer) leaves bounds in the table that speed up the
 *     others ("lazy SMP"). When the interval is narrower than the number of threads, the
 *     extra threads repeat a probe with a slightly different move ordering to diversify.
 *
 * The result is exactly the one of the sequential solver.
 */
typedef struct parallel_solver parallel_solver;

/* Creates a solver using nb_threads threads (>= 1). Returns NULL on allocation failure. */
parallel_solver* parallel_solver_new(int nb_threads);
void parallel_solver_free(parallel_solver* ps);

/* Same contract as solver_solve(); *g is left unchanged. Not reentrant: one call at a time. */
int parallel_solver_solve(parallel_solver* ps, game* g, bool weak);

/* Total number of nodes explored by all the threads during the last call to parallel_solver_solve(). */
unsigned long long parallel_solver_node_count(const parallel_solver* ps);

#endif
