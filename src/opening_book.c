#define _POSIX_C_SOURCE 200809L   /* clock_gettime() and nanosleep() are hidden by -std=c11 */

#include "opening_book.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "parallel_solver.h"
#include "solver.h"
#include "transposition_table.h"

/* ---------------------------------------------------------------------------------------------
   File format (native endianness: the file is a cache, not meant to be shared between machines)
     header : book_header
     entries: `count` uint64_t, sorted, each one (canonical key << SCORE_BITS) | (score + SCORE_OFFSET)
   --------------------------------------------------------------------------------------------- */

#define MAGIC "C4BOOK1"
#define SCORE_BITS 7
#define SCORE_OFFSET 64

_Static_assert(NCOLS * COL_BITS + SCORE_BITS <= 64, "an entry must fit in 64 bits");

typedef struct {
    char magic[8];       /* MAGIC, '\0' terminated */
    uint32_t nrows;      /* board of the program that generated the book */
    uint32_t ncols;
    uint32_t depth;
    uint32_t reserved;   /* 0 */
    uint64_t count;      /* number of entries */
} book_header;

static inline uint64_t entry_key(uint64_t entry) { return entry >> SCORE_BITS; }
static inline int entry_score(uint64_t entry) {
    return (int)(entry & ((UINT64_C(1) << SCORE_BITS) - 1)) - SCORE_OFFSET;
}
static inline uint64_t make_entry(uint64_t key, int score) {
    return (key << SCORE_BITS) | (uint64_t)(score + SCORE_OFFSET);
}

static int compare_u64(const void* a, const void* b) {
    uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b;
    return (x > y) - (x < y);
}

/* ---------------------------------------------------------------------------------------------
   Lookup
   --------------------------------------------------------------------------------------------- */

int opening_book_get(const opening_book* book, const game* g) {
    if (book == NULL || g->nb_half_moves > book->depth) return OPENING_BOOK_MISSING;
    return opening_book_get_key(book, canonical_key_from_game(g));
}

int opening_book_get_key(const opening_book* book, uint64_t key) {
    size_t lo = 0, hi = book->count;   /* binary search in [lo, hi) */
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint64_t k = entry_key(book->entries[mid]);
        if (k == key) return entry_score(book->entries[mid]);
        if (k < key) lo = mid + 1;
        else hi = mid;
    }
    return OPENING_BOOK_MISSING;   /* final position: not stored */
}

/* ---------------------------------------------------------------------------------------------
   Load
   --------------------------------------------------------------------------------------------- */

/* Reads the header and checks it. Prints the reason and returns false if the file is invalid. */
static bool read_header(FILE* f, const char* path, book_header* h) {
    if (fread(h, sizeof *h, 1, f) != 1 || memcmp(h->magic, MAGIC, sizeof MAGIC) != 0) {
        fprintf(stderr, "%s: not an opening book\n", path);
        return false;
    }
    if (h->nrows != NROWS || h->ncols != NCOLS) {
        fprintf(stderr, "%s: book generated for a %ux%u board, not %dx%d\n", path, h->ncols, h->nrows, NCOLS, NROWS);
        return false;
    }
    return true;
}

opening_book* opening_book_load(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) return NULL;   /* no book: not an error */

    book_header h;
    opening_book* book = NULL;
    uint64_t* entries = NULL;

    if (!read_header(f, path, &h)) goto fail;

    book = malloc(sizeof(*book));
    entries = malloc((h.count + 1) * sizeof(uint64_t));
    if (book == NULL || entries == NULL) {
        fprintf(stderr, "%s: not enough memory\n", path);
        goto fail;
    }
    if (fread(entries, sizeof(uint64_t), h.count, f) != h.count || fgetc(f) != EOF) {
        fprintf(stderr, "%s: truncated or corrupted file\n", path);
        goto fail;
    }

    fclose(f);
    book->depth = (int)h.depth;
    book->count = (size_t)h.count;
    book->entries = entries;
    return book;

fail:
    fclose(f);
    free(book);
    free(entries);
    return NULL;
}

void opening_book_free(opening_book* book) {
    if (book == NULL) return;
    free(book->entries);
    free(book);
}

/* ---------------------------------------------------------------------------------------------
   Generation
     1. enumerate the positions, level by level (one level per number of stones);
     2. solve the deepest level with the solver;
     3. deduce the shallower levels by negamax from the deeper ones, without any search.
   --------------------------------------------------------------------------------------------- */

/* The non final positions with the same number of stones, sorted by canonical key. */
typedef struct {
    uint64_t* keys;
    int8_t* scores;
    size_t count;
} level;

static int level_score(const level* l, uint64_t key) {
    const uint64_t* found = bsearch(&key, l->keys, l->count, sizeof(uint64_t), compare_u64);
    return found == NULL ? OPENING_BOOK_MISSING : l->scores[found - l->keys];
}

static size_t level_index(const level* l, uint64_t key) {
    const uint64_t* found = bsearch(&key, l->keys, l->count, sizeof(uint64_t), compare_u64);
    return (size_t)(found - l->keys);
}

/* Builds next (the positions with one more stone) from prev. Returns false on allocation failure. */
static bool expand_level(const level* prev, level* next) {
    uint64_t* keys = malloc((prev->count * NCOLS + 1) * sizeof(uint64_t));
    if (keys == NULL) return false;

    size_t n = 0;
    for (size_t i = 0; i < prev->count; i++) {
        game g = game_from_key(prev->keys[i]), child;
        for (int col = 0; col < NCOLS; col++) {
            if (!is_valid_move(&g, col)) continue;
            drop_piece_and_copy(&g, &child, col);
            if (!has_won(&child)) keys[n++] = canonical_key_from_game(&child);
        }
    }

    /* Sort, then remove the duplicates (transpositions and mirrors) */
    qsort(keys, n, sizeof(uint64_t), compare_u64);
    size_t unique = 0;
    for (size_t i = 0; i < n; i++)
        if (unique == 0 || keys[i] != keys[unique - 1]) keys[unique++] = keys[i];

    next->keys = keys;
    next->count = unique;
    next->scores = malloc((unique + 1) * sizeof(int8_t));
    return next->scores != NULL;
}

/* Exact score of every position of l, by negamax over the next level (already solved). */
static void deduce_level(level* l, const level* next) {
    for (size_t i = 0; i < l->count; i++) {
        game g = game_from_key(l->keys[i]), child;
        int best = -NB_CELLS;

        for (int col = 0; col < NCOLS; col++) {
            if (!is_valid_move(&g, col)) continue;
            drop_piece_and_copy(&g, &child, col);

            int score;
            if (has_won(&child)) score = score_win_now(g.nb_half_moves);
            else if (child.nb_half_moves >= NB_CELLS) score = 0;
            else score = -level_score(next, canonical_key_from_game(&child));
            if (score > best) best = score;
        }
        l->scores[i] = (int8_t)best;
    }
}

/* ---- Order of the positions to solve ---- */

static void dfs_order_rec(const level* levels, int depth, int d, size_t index,
                          bool** visited, size_t* order, size_t* n) {
    if (d == depth) {
        order[(*n)++] = index;
        return;
    }
    game g = game_from_key(levels[d].keys[index]), child;
    for (int i = 0; i < NCOLS; i++) {
        int col = center_column(i);
        if (!is_valid_move(&g, col)) continue;
        drop_piece_and_copy(&g, &child, col);
        if (has_won(&child)) continue;

        size_t j = level_index(&levels[d + 1], canonical_key_from_game(&child));
        if (visited[d + 1][j]) continue;
        visited[d + 1][j] = true;
        dfs_order_rec(levels, depth, d + 1, j, visited, order, n);
    }
}

/* Order in which the positions of levels[depth] are solved: a depth-first walk from the empty
   board, so that siblings (positions that differ by one stone) are next to each other. The workers
   take consecutive positions, so they search similar trees at the same time and reuse each
   other's entries in the shared transposition table. Returns NULL on allocation failure. */
static size_t* dfs_order(const level* levels, int depth) {
    size_t* order = malloc((levels[depth].count + 1) * sizeof(size_t));
    bool** visited = calloc((size_t)depth + 1, sizeof(bool*));
    bool ok = order != NULL && visited != NULL;
    for (int d = 0; ok && d <= depth; d++) {
        visited[d] = calloc(levels[d].count + 1, sizeof(bool));
        ok = visited[d] != NULL;
    }

    if (ok) {
        size_t n = 0;
        dfs_order_rec(levels, depth, 0, 0, visited, order, &n);
    }
    for (int d = 0; visited != NULL && d <= depth; d++) free(visited[d]);
    free(visited);
    if (!ok) {
        free(order);
        return NULL;
    }
    return order;
}

/* ---- Solving the deepest level ---- */

static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void print_progress(int depth, size_t done, size_t count, double elapsed) {
    double eta = done == 0 ? 0 : elapsed / (double)done * (double)(count - done);
    fprintf(stderr, "\rdepth %d: %zu / %zu positions solved (%.1f %%), %.0f s elapsed, ~%.0f s left   ",
            depth, done, count, 100.0 * (double)done / (double)count, elapsed, eta);
}

/*
 * Exact score of g, by null-window probes like solver_solve(), but:
 *   - the first two probes are centred on `guess` (the score of a neighbouring position): when the
 *     guess is right, 2 probes are enough instead of 4 to 6;
 *   - the generation of the transposition table is not incremented: the table is shared by all
 *     the workers and all the positions, and its expensive entries must stay protected.
 */
static int solve_with_guess(solver* s, game* g, int guess) {
    int lo = score_min(g->nb_half_moves);
    int hi = score_max(g->nb_half_moves);
    int nb_probes = 0;
    bool greater = false;   /* result of the last probe */

    while (lo < hi) {
        int med;
        if (nb_probes == 0) med = guess;          /* score > guess ? */
        else if (nb_probes == 1) med = greater
                                     ? lo         /* yes: score > lo ?      (no  => score == lo) */
                                     : hi - 1;    /* no:  score > hi - 1 ?  (yes => score == hi) */
        else med = next_probe(lo, hi);            /* wrong guess: usual bisection */
        if (med < lo) med = lo;
        if (med >= hi) med = hi - 1;
        nb_probes++;

        int r = alphabeta(s, g, med, med + 1, false);
        greater = r > med;
        if (greater) lo = r;
        else hi = r;
    }
    return lo;
}

/* Work shared by the threads that solve a level. */
typedef struct {
    level* l;
    const size_t* order;
    transposition_table* table;
    _Atomic size_t next;    /* next position (index in order[]) to hand out */
    _Atomic size_t done;    /* positions solved */
    _Atomic bool failed;
} book_job;

static void* book_worker(void* arg) {
    book_job* job = arg;
    solver* s = solver_new_shared(job->table);
    if (s == NULL) {
        atomic_store(&job->failed, true);
        return NULL;
    }

    int guess = 0;   /* score of this worker's previous position: a close relative */
    for (;;) {
        size_t i = atomic_fetch_add(&job->next, 1);
        if (i >= job->l->count || atomic_load(&job->failed)) break;

        size_t index = job->order[i];
        game g = game_from_key(job->l->keys[index]);
        guess = solve_with_guess(s, &g, guess);
        job->l->scores[index] = (int8_t)guess;
        atomic_fetch_add(&job->done, 1);
    }
    solver_free(s);
    return NULL;
}

/* Starts the workers, prints the progress until they are done, and joins them. */
static void run_workers(book_job* job, int depth, int nb_threads) {
    pthread_t* threads = malloc((size_t)nb_threads * sizeof(pthread_t));
    double start = now_s();
    int started = 0;
    while (threads != NULL && started < nb_threads && pthread_create(&threads[started], NULL, book_worker, job) == 0)
        started++;
    if (started == 0) atomic_store(&job->failed, true);

    while (started > 0 && !atomic_load(&job->failed) && atomic_load(&job->done) < job->l->count) {
        struct timespec pause = { .tv_sec = 1, .tv_nsec = 0 };
        nanosleep(&pause, NULL);
        print_progress(depth, atomic_load(&job->done), job->l->count, now_s() - start);
    }
    for (int t = 0; t < started; t++) pthread_join(threads[t], NULL);
    free(threads);
    print_progress(depth, atomic_load(&job->done), job->l->count, now_s() - start);
    fprintf(stderr, "\n");
}

/* Few positions (very small depth): not enough to keep every thread busy, so they are solved one
   after the other, each one by all the threads (parallel solver). */
static bool solve_one_by_one(level* l, int depth, int nb_threads) {
    parallel_solver* ps = parallel_solver_new(nb_threads);
    if (ps == NULL) return false;

    double start = now_s();
    for (size_t i = 0; i < l->count; i++) {
        game g = game_from_key(l->keys[i]);
        l->scores[i] = (int8_t)parallel_solver_solve(ps, &g, false);
        print_progress(depth, i + 1, l->count, now_s() - start);
    }
    fprintf(stderr, "\n");
    parallel_solver_free(ps);
    return true;
}

/*
 * Solves every position of levels[depth]. Each thread runs a SEQUENTIAL solver on its own
 * positions, all sharing one transposition table. With thousands of positions to solve, this
 * parallelism is almost perfect, whereas splitting each small search between the threads (as the
 * parallel solver does) wastes most of their time: about 18 times faster on 18 threads.
 */
static bool solve_level(level* levels, int depth, int nb_threads) {
    level* l = &levels[depth];
    if (l->count == 0) return true;
    if (nb_threads > 1 && l->count < 4 * (size_t)nb_threads) return solve_one_by_one(l, depth, nb_threads);

    size_t* order = dfs_order(levels, depth);
    transposition_table table;
    if (order == NULL || transposition_table_init(&table) != 0) {
        free(order);
        return false;
    }
    transposition_table_new_search(&table);   /* one single generation for the whole book */

    book_job job = { .l = l, .order = order, .table = &table };
    atomic_init(&job.next, 0);
    atomic_init(&job.done, 0);
    atomic_init(&job.failed, false);
    run_workers(&job, depth, nb_threads);

    transposition_table_destroy(&table);
    free(order);
    return !atomic_load(&job.failed);
}

/* ---- Saving ---- */

/* Writes every level to path. The file is first written to "<path>.tmp", then renamed: the book
   only exists once it is complete. */
static bool save(const char* path, int depth, const level* levels) {
    size_t count = 0;
    for (int d = 0; d <= depth; d++) count += levels[d].count;

    uint64_t* entries = malloc((count + 1) * sizeof(uint64_t));
    if (entries == NULL) return false;
    size_t n = 0;
    for (int d = 0; d <= depth; d++)
        for (size_t i = 0; i < levels[d].count; i++)
            entries[n++] = make_entry(levels[d].keys[i], levels[d].scores[i]);
    /* Keys of different levels never collide (different number of stones): sorting the entries
       sorts the keys. */
    qsort(entries, count, sizeof(uint64_t), compare_u64);

    book_header h;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, MAGIC, sizeof MAGIC);
    h.nrows = NROWS;
    h.ncols = NCOLS;
    h.depth = (uint32_t)depth;
    h.count = count;

    char tmp[4096];
    bool ok = snprintf(tmp, sizeof tmp, "%s.tmp", path) < (int)sizeof tmp;
    FILE* f = ok ? fopen(tmp, "wb") : NULL;
    ok = f != NULL
      && fwrite(&h, sizeof h, 1, f) == 1
      && fwrite(entries, sizeof(uint64_t), count, f) == count;
    if (f != NULL && fclose(f) != 0) ok = false;
    free(entries);

    if (!ok || rename(tmp, path) != 0) {
        perror(path);
        remove(tmp);
        return false;
    }
    fprintf(stderr, "%s: %zu positions (depth <= %d), %zu bytes\n", path, count, depth, sizeof h + count * sizeof(uint64_t));
    return true;
}

int opening_book_generate(const char* path, int depth, int nb_threads) {
    if (depth < 0 || depth >= NB_CELLS) {
        fprintf(stderr, "opening book: invalid depth %d\n", depth);
        return -1;
    }
    if (nb_threads < 1) nb_threads = 1;

    level* levels = calloc((size_t)depth + 1, sizeof(level));
    bool ok = levels != NULL;

    if (ok) {   /* level 0: the empty board */
        game empty = empty_game();
        levels[0].keys = malloc(sizeof(uint64_t));
        levels[0].scores = malloc(sizeof(int8_t));
        ok = levels[0].keys != NULL && levels[0].scores != NULL;
        if (ok) {
            levels[0].keys[0] = canonical_key_from_game(&empty);
            levels[0].count = 1;
        }
    }
    for (int d = 1; ok && d <= depth; d++) ok = expand_level(&levels[d - 1], &levels[d]);

    ok = ok && solve_level(levels, depth, nb_threads);
    if (ok) {
        for (int d = depth - 1; d >= 0; d--) deduce_level(&levels[d], &levels[d + 1]);
        fprintf(stderr, "empty board: score %d\n", levels[0].scores[0]);
        ok = save(path, depth, levels);
    }

    if (!ok) fprintf(stderr, "opening book: generation failed\n");
    for (int d = 0; levels != NULL && d <= depth; d++) {
        free(levels[d].keys);
        free(levels[d].scores);
    }
    free(levels);
    return ok ? 0 : -1;
}
