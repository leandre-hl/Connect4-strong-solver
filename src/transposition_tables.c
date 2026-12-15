#include "transpositon_tables.h"

#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#define KEY_MASK 0x00FFFFFFFFFFFFFFULL

/*
 * A bound and its type share one byte (0 means empty):
 *   upper bound: score + LIMIT + 1               -> [1, 2*LIMIT+1]
 *   lower bound: score + LIMIT + 1 + (2*LIMIT+1) -> [2*LIMIT+2, 4*LIMIT+2]
 * Entry layout: (key << 8) | packed bound. The whole 56-bit key is stored, so there are no
 * false positives (the previous 32-bit key relied on the Chinese remainder theorem).
 */
#define UPPER_RANGE (2 * TT_SCORE_LIMIT + 1)
_Static_assert(2 * UPPER_RANGE <= 255, "encoded bound must fit in a byte");

int transposition_table_init(transposition_table* table) {
    table->entries = malloc(TRANSPOSITION_TABLE_SIZE * sizeof(*table->entries));
    if (table->entries == NULL) return 1;

    transposition_table_reset(table);
    return 0;
}

void transposition_table_destroy(transposition_table* table) {
    free((void*)table->entries);
    table->entries = NULL;
}

void transposition_table_reset(transposition_table* table) {
    memset((void*)table->entries, 0, TRANSPOSITION_TABLE_SIZE * sizeof(*table->entries));
}

void transposition_table_put(transposition_table* table, uint64_t key, int8_t value, bool is_lower_bound) {
    key &= KEY_MASK;
    size_t index = key % TRANSPOSITION_TABLE_SIZE;

    uint64_t packed = (uint64_t)(value + TT_SCORE_LIMIT + 1 + (is_lower_bound ? UPPER_RANGE : 0));
    atomic_store_explicit(&table->entries[index], (key << 8) | packed, memory_order_relaxed);
}

int8_t transposition_table_get(const transposition_table* table, uint64_t key, bool* is_lower_bound) {
    key &= KEY_MASK;
    size_t index = key % TRANSPOSITION_TABLE_SIZE;

    uint64_t entry = atomic_load_explicit(&table->entries[index], memory_order_relaxed);
    int packed = (int)(entry & 0xFF);

    if (packed != 0 && (entry >> 8) == key) {
        *is_lower_bound = packed > UPPER_RANGE;
        return (int8_t)(packed - TT_SCORE_LIMIT - 1 - (*is_lower_bound ? UPPER_RANGE : 0));
    }

    return TT_MISSING;
}
