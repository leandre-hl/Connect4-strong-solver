#ifndef TRANSPOSITON_TABLES_H
#define TRANSPOSITON_TABLES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdatomic.h>

#define TRANSPOSITION_TABLE_SIZE ((1u << 25) + 9u)   /* Prime number near 2^23. Must at least be odd for optimisation. */
#define TT_MISSING -128
#define TT_SCORE_LIMIT 21   /* Max |score| storable; 7x6 scores lie in [-18, 18]. */

/*
 * Thread-safe (lock-free) table. Each entry is ONE 64-bit word: the 56-bit key in the upper
 * bits and the packed bound in the low byte. Because key and value are read and written in a
 * single atomic access, a reader can never see a key from one write and a value from another.
 * A concurrent overwrite just loses an entry, which is harmless for a cache.
 */
typedef struct {
    _Atomic uint64_t* entries;
} transposition_table;

/*
 * Initialize the transposition table.
 * Returns 0 on success, 1 on allocation failure.
 */
int transposition_table_init(transposition_table* table);

/* Free the memory used by the table. */
void transposition_table_destroy(transposition_table* table);

/* Clear all entries from the table. Not thread-safe: call it while no search is running. */
void transposition_table_reset(transposition_table* table);

/*
 * Store a score bound associated with a key (safe to call from several threads).
 * Keys are limited to 56 bits.
 * If is_lower_bound is true, the true score is >= value, otherwise it is <= value.
 * Scores must lie in [-TT_SCORE_LIMIT, TT_SCORE_LIMIT].
 */
void transposition_table_put(transposition_table* table, uint64_t key, int8_t value, bool is_lower_bound);

/*
 * Retrieve the bound associated with a key (safe to call from several threads).
 * Returns TT_MISSING if the key is not present; otherwise returns the bound
 * and sets *is_lower_bound to its type.
 */
int8_t transposition_table_get(const transposition_table* table, uint64_t key, bool* is_lower_bound);

#endif
