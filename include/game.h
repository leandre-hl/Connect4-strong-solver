#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>

#define NROWS 6
#define NCOLS 7


/* 
Bitboard bit ordering on a 6x7 game : 
row 6 (sentinel)   .  .   .   .   .   .   .
row 5              5  12  19  26  33  40  47
row 4              4  11  18  25  32  39  46
row 3              3  10  17  24  31  38  45
row 2              2   9  16  23  30  37  44
row 1              1   8  15  22  29  36  43
row 0              0   7  14  21  28  35  42
column             0   1   2   3   4   5   6
*/

extern uint64_t top_mask[NCOLS];       /* array of bitboards with the top cell of the column set to 1 */
extern uint64_t bottom_mask[NCOLS];    /* array of bitboards with the bottom cell of the column set to 1 */
extern uint64_t bottom_mask_all;       /* bitboard with the bottom cells of each column set to 1 */
extern uint64_t board_mask;            /* bitborad with all cells set to 1 (but not the sentinel bits) */
extern bool masks_ready;

/* Bitboards use NROWS + 1 bits per column (one sentinel bit on top). */
_Static_assert(NCOLS * (NROWS + 1) <= 64, "board too large for a 64-bit bitboard");
_Static_assert(NCOLS % 2 == 1, "mirror_key() assumes an odd number of columns");

typedef struct {
    uint64_t position;   /* bitboard representing the stones of the current player */
    uint64_t mask;       /* bitboard representing the occupied cells */
    int nb_half_moves;
    int curr_player;     /* 0 for yellow (first player), 1 for red */
} game;

game* init_game(void);
void free_game(game* g);
void copy_game(game* g_src, game* g_dest);

/* Unique key of a position (at most NCOLS * (NROWS + 1) = 49 bits). Inline: computed in every node. */
static inline uint64_t key_from_game(const game* g) {
    return g->position + g->mask + bottom_mask_all;
}

/* Key of the mirrored position (columns reversed left <-> right). */
static inline uint64_t mirror_key(uint64_t key) {
    const uint64_t column = (UINT64_C(1) << (NROWS + 1)) - 1;
    uint64_t mirrored = key & (column << ((NCOLS / 2) * (NROWS + 1)));   /* central column (NCOLS odd) stays */

    for (int c = 0; c < NCOLS / 2; c++) {
        int shift = (NCOLS - 1 - 2 * c) * (NROWS + 1);
        mirrored |= (key & (column << (c * (NROWS + 1)))) << shift;
        mirrored |= (key >> shift) & (column << (c * (NROWS + 1)));
    }
    return mirrored;
}

/* Same key for a position and its mirror (the smaller of the two): both have the same score,
   so using it in the transposition table halves the number of distinct positions to solve. */
static inline uint64_t canonical_key_from_game(const game* g) {
    uint64_t key = key_from_game(g);
    uint64_t mirrored = mirror_key(key);
    return mirrored < key ? mirrored : key;
}

bool is_valid_move(game* g, int col);
void drop_piece(game* g, int col);
void drop_piece_and_copy(game* g_src, game* g_dest, int col);
bool has_won(game* g);
/* Builds a position from a sequence of columns numbered 1 to 7 (e.g. "4453").
   Returns NULL if the sequence is invalid: unknown column, full column, or moves after a win. */
game* load_position_from_sequence(const char* sequence);

#endif