#include "transpositon_tables.h"

#include <stdlib.h>
#include <string.h>

#define KEY_MASK 0x00FFFFFFFFFFFFFFULL

int transposition_table_init(transposition_table* table) {
    table->keys = malloc(TRANSPOSITION_TABLE_SIZE * sizeof(*table->keys));
    table->values = malloc(TRANSPOSITION_TABLE_SIZE * sizeof(*table->values));

    if (table->keys == NULL || table->values == NULL) {
        free(table->keys);
        free(table->values);
        table->keys = NULL;
        table->values = NULL;
        return 1;
    }

    transposition_table_reset(table);
    return 0;
}

void transposition_table_destroy(transposition_table* table) {
    free(table->keys);
    free(table->values);
}

void transposition_table_reset(transposition_table* table) {
    memset(table->keys, 0, TRANSPOSITION_TABLE_SIZE * sizeof(*table->keys));
    memset(table->values, (uint8_t)TT_MISSING, TRANSPOSITION_TABLE_SIZE * sizeof(*table->values));
}

void transposition_table_put(transposition_table* table, uint64_t key, int8_t value) {
    key &= KEY_MASK;

    size_t index = key % TRANSPOSITION_TABLE_SIZE;

    /* We can save only the 32 firt bits of key thanks to Chineese remainder theorem */
    table->keys[index] = key;
    table->values[index] = value;
}

int8_t transposition_table_get(const transposition_table* table, uint64_t key) {
    key &= KEY_MASK;

    size_t index = key % TRANSPOSITION_TABLE_SIZE;

    
    if (table->values[index] != (uint8_t)TT_MISSING && table->keys[index] == (uint32_t)key) {
        return table->values[index];
    }

    return TT_MISSING;
}