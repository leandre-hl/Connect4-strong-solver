#include "parallel_solver.h"

#include <pthread.h>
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
    transposition_table table;
    worker* workers;

    /* Per-call state */
    search_bounds bounds;
    pthread_mutex_t bounds_lock;   /* serializes the updates of the bounds (reads are lock-free) */
    bool weak;
};

/* Probe of the sequential solver: median of the interval, biased towards 0 where searches are cheap. */
static int default_probe(int lo, int hi) {
    int med = lo + (hi - lo) / 2;
    if (med <= 0 && lo / 2 < med)
        med = lo / 2;
    else if (med >= 0 && hi / 2 > med)
        med = hi / 2;
    return med;
}

/* Value in [lo, hi - 1] probed by thread `id` out of `n`: the centre of its bucket when the
   interval is cut into n equal parts. Thread 0 keeps the sequential choice. */
static int probe_of(int id, int n, int lo, int hi) {
    if (id == 0) return default_probe(lo, hi);

    int v = lo + ((hi - lo) * (2 * id + 1)) / (2 * n);
    return v < lo ? lo : (v > hi - 1 ? hi - 1 : v);
}

static void* worker_main(void* arg) {
    worker* w = arg;
    parallel_solver* ps = w->owner;
    solver* s = w->s;

    s->ctrl = &ps->bounds;

    for (;;) {
        int lo = atomic_load(&ps->bounds.lo);
        int hi = atomic_load(&ps->bounds.hi);
        if (lo >= hi) break;

        int med = probe_of(w->id, ps->nb_threads, lo, hi);

        /* If a lower-numbered thread picks the same value, repeat it with a different move ordering */
        s->variant = 0;
        for (int j = 0; j < w->id; j++) {
            if (probe_of(j, ps->nb_threads, lo, hi) == med) {
                s->variant = w->id;
                break;
            }
        }

        s->probe = med;
        s->aborted = false;
        int r = alphabeta(s, w->g, med, med + 1, ps->weak);
        if (s->aborted) continue;       /* probe obsolete: look at the new interval */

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

    return NULL;
}

parallel_solver* parallel_solver_new(int nb_threads) {
    if (nb_threads < 1) nb_threads = 1;

    parallel_solver* ps = calloc(1, sizeof(*ps));
    if (ps == NULL) return NULL;

    ps->nb_threads = nb_threads;
    ps->workers = calloc((size_t)nb_threads, sizeof(*ps->workers));
    if (ps->workers == NULL || transposition_table_init(&ps->table)) {
        free(ps->workers);
        free(ps);
        return NULL;
    }
    pthread_mutex_init(&ps->bounds_lock, NULL);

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
    }
    return ps;
}

void parallel_solver_free(parallel_solver* ps) {
    if (ps == NULL) return;

    for (int i = 0; i < ps->nb_threads; i++) {
        if (ps->workers[i].s != NULL) solver_free(ps->workers[i].s);
        free(ps->workers[i].g);
    }
    pthread_mutex_destroy(&ps->bounds_lock);
    transposition_table_destroy(&ps->table);
    free(ps->workers);
    free(ps);
}

int parallel_solver_solve(parallel_solver* ps, game* g, bool weak) {
    int lo, hi;
    if (weak) {
        lo = -1;
        hi = +1;
    }
    else {
        lo = -(NCOLS*NROWS - g->nb_half_moves) / 2;
        hi = (NCOLS*NROWS + 1 - g->nb_half_moves) / 2;
    }
    atomic_store(&ps->bounds.lo, lo);
    atomic_store(&ps->bounds.hi, hi);
    ps->weak = weak;

    /* The calling thread is worker 0: only nb_threads - 1 threads are spawned */
    int started = 1;
    for (int i = 0; i < ps->nb_threads; i++) {
        copy_game(g, ps->workers[i].g);
        ps->workers[i].s->node_count = 0;
    }
    for (; started < ps->nb_threads; started++) {
        if (pthread_create(&ps->workers[started].thread, NULL, worker_main, &ps->workers[started]) != 0)
            break;   /* could not create more threads: continue with the ones we have */
    }
    worker_main(&ps->workers[0]);
    for (int i = 1; i < started; i++) pthread_join(ps->workers[i].thread, NULL);

    return atomic_load(&ps->bounds.lo);
}

unsigned long long parallel_solver_node_count(const parallel_solver* ps) {
    unsigned long long total = 0;
    for (int i = 0; i < ps->nb_threads; i++) total += ps->workers[i].s->node_count;
    return total;
}
