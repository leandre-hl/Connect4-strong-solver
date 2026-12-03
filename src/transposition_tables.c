#include "transpositon_tables.h"

#include <stdlib.h>
#include <string.h>

#define KEY_MASK 0x00FFFFFFFFFFFFFFULL

int transposition_table_init(transposition_table* table) {
    table->entries = calloc(TRANSPOSITION_TABLE_SIZE, sizeof(uint64_t));
    
    return table->entries == NULL;
}

void transposition_table_destroy(transposition_table* table) {
    free(table->entries);
    table->entries = NULL;
}

void transposition_table_reset(transposition_table* table) {
    memset(table->entries, 0, TRANSPOSITION_TABLE_SIZE * sizeof(uint64_t));
}

void transposition_table_put(transposition_table* table, uint64_t key, int8_t value) {
    key &= KEY_MASK;

    size_t index = key % TRANSPOSITION_TABLE_SIZE;

    /* Pack the 56-bit key and the 8-bit value into a single 64-bit entry. */
    table->entries[index] = key | ((uint64_t)value << 56);
}

int8_t transposition_table_get(const transposition_table* table, uint64_t key) {
    key &= KEY_MASK;

    size_t index = key % TRANSPOSITION_TABLE_SIZE;

    uint64_t entry = table->entries[index];

    uint64_t stored_key = entry & KEY_MASK;
    int8_t  stored_value = (int8_t)(entry >> 56);

    if (stored_key == key) {
        return stored_value;
    }

    return TT_MISSING;
}