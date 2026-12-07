#ifndef TRANSPOSITON_TABLES_H
#define TRANSPOSITON_TABLES_H

#include <stdint.h>
#include <stddef.h>

#define TRANSPOSITION_TABLE_SIZE ((1u << 23) + 9u)   /* Prime number near 2^23. Must at least be odd for optimisation. */
#define TT_MISSING -128

typedef struct {
    uint32_t* keys;
    uint8_t* values;
} transposition_table;

/*
 * Initialize the transposition table.
 * Returns 1 on success, 0 on allocation failure.
 */
int transposition_table_init(transposition_table* table);

/* Free the memory used by the table. */
void transposition_table_destroy(transposition_table* table);

/* Clear all entries from the table. */
void transposition_table_reset(transposition_table* table);

/*
 * Store a value associated with a key.
 * Keys are limited to 56 bits.
 * A value of -128 is reserved to indicate an empty entry.
 */
void transposition_table_put(transposition_table* table, uint64_t key, int8_t value);

/*
 * Retrieve the value associated with a key.
 * Returns TT_MISSING if the key is not present.
 */
int8_t transposition_table_get(const transposition_table* table, uint64_t key);

#endif