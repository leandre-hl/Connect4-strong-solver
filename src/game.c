#include "game.h"

game game_from_key(uint64_t key) {
    const uint64_t column = (UINT64_C(1) << COL_BITS) - 1;
    game g = empty_game();

    for (int c = 0; c < NCOLS; c++) {
        int shift = c * COL_BITS;
        uint64_t bits = (key >> shift) & column;      /* never 0: it contains the height marker */
        int height = 63 - __builtin_clzll(bits);      /* highest set bit */
        uint64_t stones = (UINT64_C(1) << height) - 1;

        g.mask |= stones << shift;
        g.position |= (bits & stones) << shift;
        g.nb_half_moves += height;
    }
    return g;
}

bool game_from_sequence(const char* sequence, game* g) {
    *g = empty_game();

    for (int i = 0; sequence[i] != '\0'; i++) {
        int col = sequence[i] - '1';
        if (col < 0 || col >= NCOLS || !is_valid_move(g, col)) return false;
        if (has_won(g)) return false;   /* a move after the end of the game */
        drop_piece(g, col);
    }
    return true;
}
