#ifndef PARALLEL_SOLVER_H
#define PARALLEL_SOLVER_H

#include <stdbool.h>

#include "game.h"
#include "opening_book.h"

/*
 * Multithreaded solver.
 *
 * Strategy: the sequential solver finds the score with a series of null-window searches
 * ("is the score > med ?") that narrow an interval [lo, hi]. Here all the threads search the SAME
 * probe together, and split its tree between them:
 *
 *  1. ABDADA: a shared table busy[] counts the threads searching each shallow position. In a
 *     node, a thread postpones the moves another thread is already exploring and searches the
 *     free ones first; when it comes back to a postponed move, its result is usually in the
 *     transposition table. Below the root the first move is never postponed (Young Brothers
 *     Wait): the siblings are only searched in parallel once the eldest one has failed to cut.
 *  2. They share ONE lock-free transposition table, through which they reuse each other's results.
 *
 * The first thread to finish the probe tightens the shared interval; the others notice that
 * their probe became useless, abort and start the next one. In a shallow node, a thread also
 * re-reads the table between two moves and leaves the node if another thread has finished it.
 *
 * The helper threads are created once, by parallel_solver_new(), and sleep between searches.
 * The calling thread starts each search alone, with a small node budget: easy positions are
 * solved without waking anybody, and on the others the helpers join (the work already done is
 * in the table).
 *
 * Giving each thread a different probe was tried first: it duplicates much more work, because
 * most of these probes do not end up deciding the answer.
 *
 * The result is exactly the one of the sequential solver.
 */
typedef struct parallel_solver parallel_solver;

/* Creates a solver using nb_threads threads (>= 1). Returns NULL on allocation failure. */
parallel_solver* parallel_solver_new(int nb_threads);
void parallel_solver_free(parallel_solver* ps);

/* Gives every thread the opening book (NULL: none). The book is not owned: it must outlive the
   solver. Call it between two searches. */
void parallel_solver_set_book(parallel_solver* ps, const opening_book* book);

/* Same contract as solver_solve(); *g is left unchanged. Not reentrant: one call at a time. */
int parallel_solver_solve(parallel_solver* ps, game* g, bool weak);

/* Same contract as solver_probe(): one null-window search, shared by all the threads. */
int parallel_solver_probe(parallel_solver* ps, game* g, int t, bool weak);

/* Total number of nodes explored by all the threads during the last call to parallel_solver_solve(). */
unsigned long long parallel_solver_node_count(const parallel_solver* ps);

#endif
