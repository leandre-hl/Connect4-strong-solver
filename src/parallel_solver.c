#include "parallel_solver.h"

#include <pthread.h>
#include <limits.h>
#include <stdlib.h>

#include "solver.h"

typedef struct parallel_solver parallel_solver;

typedef struct {
    parallel_solver* owner;
    int id;
    solver* s;         /* private search state (boards, node counter), shared table */
    game* g;           /* private copy of the root position (the search temporarily edits it) */
    pthread_t thread;
} worker;

struct parallel_solver {
    int nb_threads;
    int nb_helpers;    /* threads actually created (worker 0 is the calling thread) */
    transposition_table table;
    worker* workers;

    /* Per-call state */
    search_bounds bounds;
    pthread_mutex_t bounds_lock;   /* serializes the updates of the bounds (reads are lock-free) */
    bool weak;

    /* Thread pool: the helpers are created once and sleep between two searches */
    pthread_mutex_t pool_lock;
    pthread_cond_t start_cond;     /* signaled when a new search starts (or on shutdown) */
    pthread_cond_t done_cond;      /* signaled when the last helper has finished the search */
    unsigned job;                  /* incremented for each search the helpers must join */
    int nb_busy;                   /* helpers still working on the current search */
    bool quit;
};

/* The calling thread first searches alone with this node budget (a fraction of a millisecond):
   easy positions are solved before it runs out, and waking the helpers would cost more than it
   saves. Past it, the helpers join; the work already done is not lost, it is in the table. */
#define SOLO_NODE_BUDGET 1000ULL

/* Size of the busy[] table of ABDADA (a power of two). Only a few dozen positions are busy at
   any time, so collisions are rare. */
#define BUSY_TABLE_SIZE ((size_t)1 << 20)

/* busy[] is used in nodes with at most this number of stones (tuned on the test sets: lower
   leaves big subtrees duplicated, higher costs a shared memory access in many tiny nodes). */
#define BUSY_MAX_HALF_MOVE 28

/* Probe of the sequential solver: median of the interval, biased towards 0 where searches are cheap. */
static int default_probe(int lo, int hi) {
    int med = lo + (hi - lo) / 2;
    if (med <= 0 && lo / 2 < med)
        med = lo / 2;
    else if (med >= 0 && hi / 2 > med)
        med = hi / 2;
    return med;
}

/* Searches until the score is known (returns true), or until the worker runs out of its node
   budget (returns false). */
static bool search(worker* w) {
    parallel_solver* ps = w->owner;
    solver* s = w->s;

    s->ctrl = &ps->bounds;
    s->root_half_move = w->g->nb_half_moves;

    for (;;) {
        int lo = atomic_load(&ps->bounds.lo);
        int hi = atomic_load(&ps->bounds.hi);
        if (lo >= hi) return true;

        /* Every thread searches the same probe as the sequential solver: ABDADA spreads the threads
           over the tree of that one search. (Giving each thread its own probe wastes most of the
           work: only the probes that end up narrowing the interval matter.) */
        int med = default_probe(lo, hi);

        s->probe = med;
        s->aborted = false;
        int r = alphabeta(s, w->g, med, med + 1, ps->weak);
        if (s->aborted) {
            if (s->node_count >= s->node_limit) return false;
            continue;                   /* probe obsolete: look at the new interval */
        }

        /* r <= med: the score is <= r.  r > med: the score is >= r. Both bounds are exact facts,
           so they can be merged in any order, whatever the other threads did meanwhile. */
        pthread_mutex_lock(&ps->bounds_lock);
        if (r <= med) {
            if (r < atomic_load(&ps->bounds.hi)) atomic_store(&ps->bounds.hi, r);
        }
        else {
            if (r > atomic_load(&ps->bounds.lo)) atomic_store(&ps->bounds.lo, r);
        }
        pthread_mutex_unlock(&ps->bounds_lock);
    }
}

/* Body of the helper threads: wait for a search, join it, report, sleep again. */
static void* helper_main(void* arg) {
    worker* w = arg;
    parallel_solver* ps = w->owner;
    unsigned seen = 0;

    pthread_mutex_lock(&ps->pool_lock);
    for (;;) {
        while (ps->job == seen && !ps->quit) pthread_cond_wait(&ps->start_cond, &ps->pool_lock);
        if (ps->quit) break;
        seen = ps->job;
        pthread_mutex_unlock(&ps->pool_lock);

        search(w);

        pthread_mutex_lock(&ps->pool_lock);
        if (--ps->nb_busy == 0) pthread_cond_signal(&ps->done_cond);
    }
    pthread_mutex_unlock(&ps->pool_lock);
    return NULL;
}

parallel_solver* parallel_solver_new(int nb_threads) {
    if (nb_threads < 1) nb_threads = 1;

    parallel_solver* ps = calloc(1, sizeof(*ps));
    if (ps == NULL) return NULL;

    ps->nb_threads = nb_threads;
    pthread_mutex_init(&ps->bounds_lock, NULL);
    pthread_mutex_init(&ps->pool_lock, NULL);
    pthread_cond_init(&ps->start_cond, NULL);
    pthread_cond_init(&ps->done_cond, NULL);

    ps->workers = calloc((size_t)nb_threads, sizeof(*ps->workers));
    ps->bounds.busy = calloc(BUSY_TABLE_SIZE, sizeof(*ps->bounds.busy));
    if (ps->workers == NULL || ps->bounds.busy == NULL || transposition_table_init(&ps->table)) {
        parallel_solver_free(ps);
        return NULL;
    }
    ps->bounds.busy_mask = BUSY_TABLE_SIZE - 1;
    ps->bounds.busy_max_half_move = BUSY_MAX_HALF_MOVE;

    for (int i = 0; i < nb_threads; i++) {
        worker* w = &ps->workers[i];
        w->owner = ps;
        w->id = i;
        w->s = solver_new_shared(&ps->table);
        w->g = malloc(sizeof(*w->g));
        if (w->s == NULL || w->g == NULL) {
            parallel_solver_free(ps);
            return NULL;
        }
        w->s->node_limit = ULLONG_MAX;
    }

    /* Worker 0 is the calling thread: only nb_threads - 1 helpers are created */
    for (int i = 1; i < nb_threads; i++) {
        if (pthread_create(&ps->workers[i].thread, NULL, helper_main, &ps->workers[i]) != 0)
            break;   /* could not create more threads: continue with the ones we have */
        ps->nb_helpers++;
    }
    return ps;
}

void parallel_solver_free(parallel_solver* ps) {
    if (ps == NULL) return;

    pthread_mutex_lock(&ps->pool_lock);
    ps->quit = true;
    pthread_cond_broadcast(&ps->start_cond);
    pthread_mutex_unlock(&ps->pool_lock);
    for (int i = 1; i <= ps->nb_helpers; i++) pthread_join(ps->workers[i].thread, NULL);

    if (ps->workers != NULL) {
        for (int i = 0; i < ps->nb_threads; i++) {
            if (ps->workers[i].s != NULL) solver_free(ps->workers[i].s);
            free(ps->workers[i].g);
        }
    }
    pthread_cond_destroy(&ps->done_cond);
    pthread_cond_destroy(&ps->start_cond);
    pthread_mutex_destroy(&ps->pool_lock);
    pthread_mutex_destroy(&ps->bounds_lock);
    free((void*)ps->bounds.busy);
    if (ps->table.entries != NULL) transposition_table_destroy(&ps->table);
    free(ps->workers);
    free(ps);
}

/* Searches *g until the shared interval [lo, hi] is empty (lo >= hi), starting from the given
   interval. With the full score range, this finds the exact score; with [t, t + 1], it runs
   exactly one probe at t (see parallel_solver_probe()). */
static void run(parallel_solver* ps, game* g, bool weak, int lo, int hi) {
    atomic_store(&ps->bounds.lo, lo);
    atomic_store(&ps->bounds.hi, hi);
    ps->weak = weak;

    for (int i = 0; i <= ps->nb_helpers; i++) {
        copy_game(g, ps->workers[i].g);
        ps->workers[i].s->node_count = 0;
    }

    /* Easy position: solved alone, without waking anybody */
    worker* w0 = &ps->workers[0];
    w0->s->node_limit = ps->nb_helpers > 0 ? SOLO_NODE_BUDGET : ULLONG_MAX;
    bool done = search(w0);
    w0->s->node_limit = ULLONG_MAX;
    if (done) return;

    /* Hard position: wake the helpers and search together */
    pthread_mutex_lock(&ps->pool_lock);
    ps->nb_busy = ps->nb_helpers;
    ps->job++;
    pthread_cond_broadcast(&ps->start_cond);
    pthread_mutex_unlock(&ps->pool_lock);

    search(w0);

    pthread_mutex_lock(&ps->pool_lock);
    while (ps->nb_busy > 0) pthread_cond_wait(&ps->done_cond, &ps->pool_lock);
    pthread_mutex_unlock(&ps->pool_lock);
}

int parallel_solver_solve(parallel_solver* ps, game* g, bool weak) {
    transposition_table_new_search(&ps->table);
    if (weak) run(ps, g, true, -1, +1);
    else run(ps, g, false, -(NCOLS*NROWS - g->nb_half_moves) / 2, (NCOLS*NROWS + 1 - g->nb_half_moves) / 2);
    return atomic_load(&ps->bounds.lo);
}

int parallel_solver_probe(parallel_solver* ps, game* g, int t) {
    /* default_probe(t, t + 1) == t: the threads run the probe at t, whose result r empties the
       interval: either lo = r > t (score >= r) or hi = r <= t (score <= r). */
    run(ps, g, false, t, t + 1);
    int lo = atomic_load(&ps->bounds.lo);
    return lo > t ? lo : atomic_load(&ps->bounds.hi);
}

unsigned long long parallel_solver_node_count(const parallel_solver* ps) {
    unsigned long long total = 0;
    for (int i = 0; i < ps->nb_threads; i++) total += ps->workers[i].s->node_count;
    return total;
}
