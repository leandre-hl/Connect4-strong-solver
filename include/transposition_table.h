#ifndef TRANSPOSITION_TABLE_H
#define TRANSPOSITION_TABLE_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include "game.h"

/*
 * Transposition table: a cache of the score bounds already computed, indexed by the canonical key
 * of the position (the same position is reached by many move orders).
 *
 * Lock-free and shared by all the threads. Each entry is ONE 64-bit word, read and written with a
 * single atomic access, so a reader never sees the key of one write with the value of another:
 *
 *   bits 15..63  key (49 bits: the whole key, so there are no false positives)
 *   bits 12..14  generation of the search that wrote it
 *   bits  7..11  cost: log2 of the number of nodes the search of this position took
 *   bits  0..6   bound and its type (0 = empty entry)
 *
 * Replacement policy: two entries per bucket, in the same cache line. The first one keeps the most
 * expensive position of the current search (its subtree is the most costly to search again); the
 * second one always takes the newest position (recent positions are the most likely to be needed
 * again soon). A concurrent overwrite only loses an entry, which is harmless for a cache.
 */

/* Number of buckets (16 bytes each): 2^23 buckets = 128 MB. Odd, so that `key % TT_NB_BUCKETS`
   depends on every bit of the key (the low bits of a key only describe the first columns). */
#ifndef TT_NB_BUCKETS
#define TT_NB_BUCKETS ((1u << 23) + 9u)
#endif

#define TT_MISSING (-128)    /* returned by transposition_table_get() for an unknown key */
#define TT_SCORE_LIMIT 21    /* largest |score| that can be stored (7x6 scores lie in [-18, 18]) */
#define TT_KEY_BITS 49
#define TT_MAX_COST 31

_Static_assert(NCOLS * COL_BITS <= TT_KEY_BITS, "keys must fit in TT_KEY_BITS bits");

typedef struct {
    _Atomic uint64_t* entries;      /* 2 * TT_NB_BUCKETS entries */
    _Atomic unsigned generation;    /* see transposition_table_new_search() */
} transposition_table;

/* Returns 0 on success, 1 on allocation failure. */
int transposition_table_init(transposition_table* table);
void transposition_table_destroy(transposition_table* table);

/* Empties the table. Not thread-safe: only while no search is running. */
void transposition_table_reset(transposition_table* table);

/* Starts a new search: the entries written before are still used, but they no longer protect
   their slot against cheaper positions of the new search. */
void transposition_table_new_search(transposition_table* table);

/* Stores a bound of the score of key: score >= value if is_lower_bound, score <= value otherwise.
   |value| <= TT_SCORE_LIMIT; cost is the log2 of the number of nodes it took (capped to
   TT_MAX_COST). Thread-safe. */
void transposition_table_put(transposition_table* table, uint64_t key, int value, bool is_lower_bound, int cost);

/* Bound stored for key, with its type in *is_lower_bound, or TT_MISSING. Thread-safe. */
int transposition_table_get(const transposition_table* table, uint64_t key, bool* is_lower_bound);

/* Starts loading the bucket of key into the processor cache, so that a later get() does not wait
   for the RAM. */
static inline void transposition_table_prefetch(const transposition_table* table, uint64_t key) {
    __builtin_prefetch((const void*)&table->entries[2 * (key % TT_NB_BUCKETS)]);
}

#endif
