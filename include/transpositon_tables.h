#ifndef TRANSPOSITON_TABLES_H
#define TRANSPOSITON_TABLES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdatomic.h>

#include "game.h"

/* Number of buckets of 2 entries (16 bytes each). Odd, so that `key % size` uses every bit of
   the key. 2^23 buckets = 2^24 entries = 128 MB. */
#ifndef TT_NB_BUCKETS
#define TT_NB_BUCKETS ((1u << 23) + 9u)
#endif
#define TT_MISSING -128
#define TT_SCORE_LIMIT 21   /* Max |score| storable; 7x6 scores lie in [-18, 18]. */

/*
 * Thread-safe (lock-free) table. Each entry is ONE 64-bit word, read and written in a single
 * atomic access, so a reader can never see a key from one write and a value from another:
 *
 *   bits 15..63  key (49 bits: the whole key, so there are no false positives)
 *   bits 12..14  generation of the search that wrote it
 *   bits  7..11  cost: log2 of the number of nodes the search of this position took
 *   bits  0..6   packed bound (0 = empty entry)
 *
 * Replacement policy: two entries per bucket, in the same cache line. The first one keeps the
 * position that was the most expensive to compute (unless it comes from an older search); the
 * second one always takes the newest position. A concurrent overwrite just loses an entry,
 * which is harmless for a cache.
 */
typedef struct {
    _Atomic uint64_t* entries;      /* 2 * TT_NB_BUCKETS entries */
    _Atomic unsigned generation;    /* incremented for each new search (see transposition_table_new_search()) */
} transposition_table;

#define TT_KEY_BITS 49
_Static_assert(NCOLS * (NROWS + 1) <= TT_KEY_BITS, "keys must fit in TT_KEY_BITS bits");
#define TT_MAX_COST 31

/*
 * Initialize the transposition table.
 * Returns 0 on success, 1 on allocation failure.
 */
int transposition_table_init(transposition_table* table);

/* Free the memory used by the table. */
void transposition_table_destroy(transposition_table* table);

/* Clear all entries from the table. Not thread-safe: call it while no search is running. */
void transposition_table_reset(transposition_table* table);

/* Starts a new search: the entries written before are still used, but they no longer protect
   their slot against cheaper newer positions. */
void transposition_table_new_search(transposition_table* table);

/*
 * Store a score bound associated with a key (safe to call from several threads).
 * Keys are limited to TT_KEY_BITS bits.
 * If is_lower_bound is true, the true score is >= value, otherwise it is <= value.
 * Scores must lie in [-TT_SCORE_LIMIT, TT_SCORE_LIMIT].
 * cost: log2 of the number of nodes it took to compute this bound (capped to TT_MAX_COST).
 */
void transposition_table_put(transposition_table* table, uint64_t key, int8_t value, bool is_lower_bound, int cost);

/*
 * Retrieve the bound associated with a key (safe to call from several threads).
 * Returns TT_MISSING if the key is not present; otherwise returns the bound
 * and sets *is_lower_bound to its type.
 */
int8_t transposition_table_get(const transposition_table* table, uint64_t key, bool* is_lower_bound);

/* Asks the processor to start loading the bucket of key into the cache, so that a later
   transposition_table_get() on it does not wait for the RAM. */
static inline void transposition_table_prefetch(const transposition_table* table, uint64_t key) {
    __builtin_prefetch((const void*)&table->entries[2 * (key % TT_NB_BUCKETS)]);
}

#endif
