#include "transposition_table.h"

#include <stdlib.h>
#include <string.h>

/* Build with -DTT_STATS to print how the table was used when it is destroyed. */
#ifdef TT_STATS
#include <stdio.h>
static _Atomic unsigned long long st_get, st_hit, st_miss_empty, st_miss_other, st_put, st_put_evict;
#define STAT(x) atomic_fetch_add_explicit(&(x), 1, memory_order_relaxed)
#else
#define STAT(x) ((void)0)
#endif

/* A bound and its type share the 7 low bits, 0 meaning an empty entry:
     upper bound: score + LIMIT + 1                 -> [1, UPPER_RANGE]
     lower bound: score + LIMIT + 1 + UPPER_RANGE   -> [UPPER_RANGE + 1, 2 * UPPER_RANGE] */
#define UPPER_RANGE (2 * TT_SCORE_LIMIT + 1)
_Static_assert(2 * UPPER_RANGE <= 127, "an encoded bound must fit in 7 bits");

#define VALUE_BITS 7
#define COST_SHIFT 7
#define GEN_SHIFT 12
#define KEY_SHIFT 15
_Static_assert(KEY_SHIFT + TT_KEY_BITS <= 64, "an entry must fit in 64 bits");

#define NB_ENTRIES ((size_t)TT_NB_BUCKETS * 2)
#define ENTRY_KEY(e)   ((e) >> KEY_SHIFT)
#define ENTRY_COST(e)  ((int)(((e) >> COST_SHIFT) & 31))
#define ENTRY_GEN(e)   ((unsigned)(((e) >> GEN_SHIFT) & 7))
#define ENTRY_VALUE(e) ((int)((e) & ((1u << VALUE_BITS) - 1)))

static inline _Atomic uint64_t* bucket_of(const transposition_table* table, uint64_t key) {
    return &table->entries[2 * (key % TT_NB_BUCKETS)];
}

int transposition_table_init(transposition_table* table) {
    /* Aligned on 64 bytes, so that a bucket (16 bytes) never straddles two cache lines */
    size_t bytes = (NB_ENTRIES * sizeof(*table->entries) + 63) / 64 * 64;
    table->entries = aligned_alloc(64, bytes);
    if (table->entries == NULL) return 1;

    transposition_table_reset(table);
    return 0;
}

void transposition_table_destroy(transposition_table* table) {
#ifdef TT_STATS
    size_t used = 0;
    for (size_t i = 0; i < NB_ENTRIES; i++) used += table->entries[i] != 0;
    fprintf(stderr, "TT entries=%zu used=%.1f%% | get=%llu hit=%.1f%% miss_empty=%.1f%% miss_other_key=%.1f%% | put=%llu evict_other_key=%.1f%%\n",
        NB_ENTRIES, 100.0 * used / NB_ENTRIES, st_get,
        100.0 * st_hit / st_get, 100.0 * st_miss_empty / st_get, 100.0 * st_miss_other / st_get,
        st_put, 100.0 * st_put_evict / st_put);
#endif
    free((void*)table->entries);
    table->entries = NULL;
}

void transposition_table_reset(transposition_table* table) {
    memset((void*)table->entries, 0, NB_ENTRIES * sizeof(*table->entries));
    atomic_store(&table->generation, 0);
}

void transposition_table_new_search(transposition_table* table) {
    atomic_fetch_add_explicit(&table->generation, 1, memory_order_relaxed);
}

void transposition_table_put(transposition_table* table, uint64_t key, int value, bool is_lower_bound, int cost) {
    _Atomic uint64_t* bucket = bucket_of(table, key);
    unsigned gen = atomic_load_explicit(&table->generation, memory_order_relaxed) & 7;
    if (cost > TT_MAX_COST) cost = TT_MAX_COST;

    uint64_t packed = (uint64_t)(value + TT_SCORE_LIMIT + 1 + (is_lower_bound ? UPPER_RANGE : 0));
    uint64_t entry = (key << KEY_SHIFT) | ((uint64_t)gen << GEN_SHIFT) | ((uint64_t)cost << COST_SHIFT) | packed;

    uint64_t e0 = atomic_load_explicit(&bucket[0], memory_order_relaxed);
    STAT(st_put);
#ifdef TT_STATS
    uint64_t e1 = atomic_load_explicit(&bucket[1], memory_order_relaxed);
    #define COUNT_EVICTION() do { if (e1 != 0 && ENTRY_KEY(e1) != key) STAT(st_put_evict); } while (0)
#else
    #define COUNT_EVICTION() ((void)0)
#endif

    /* The first entry is replaced if it is empty, the same position, from an older search, or not
       more expensive than the new one. Its previous content (another position) then moves to the
       second entry, evicting what was there. */
    bool same_key = e0 != 0 && ENTRY_KEY(e0) == key;
    if (e0 == 0 || same_key || ENTRY_GEN(e0) != gen || ENTRY_COST(e0) <= cost) {
        atomic_store_explicit(&bucket[0], entry, memory_order_relaxed);
        if (e0 != 0 && !same_key) {
            COUNT_EVICTION();
            atomic_store_explicit(&bucket[1], e0, memory_order_relaxed);
        }
        return;
    }

    /* Otherwise the second entry always takes the new position */
    COUNT_EVICTION();
    atomic_store_explicit(&bucket[1], entry, memory_order_relaxed);
    #undef COUNT_EVICTION
}

int transposition_table_get(const transposition_table* table, uint64_t key, bool* is_lower_bound) {
    _Atomic uint64_t* bucket = bucket_of(table, key);
    STAT(st_get);

    for (int i = 0; i < 2; i++) {
        uint64_t entry = atomic_load_explicit(&bucket[i], memory_order_relaxed);
        int packed = ENTRY_VALUE(entry);
        if (packed != 0 && ENTRY_KEY(entry) == key) {
            STAT(st_hit);
            *is_lower_bound = packed > UPPER_RANGE;
            return packed - TT_SCORE_LIMIT - 1 - (*is_lower_bound ? UPPER_RANGE : 0);
        }
    }
#ifdef TT_STATS
    if (atomic_load_explicit(&bucket[0], memory_order_relaxed) == 0) STAT(st_miss_empty);
    else STAT(st_miss_other);
#endif
    return TT_MISSING;
}
