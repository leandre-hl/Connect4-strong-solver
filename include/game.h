#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

#define NROWS 6
#define NCOLS 7
#define NB_CELLS (NROWS * NCOLS)

/*
 * Bitboards: one bit per cell, NROWS + 1 bits per column (the extra bit on top is a sentinel that
 * is never set: an alignment test that shifts across two columns can never wrap around).
 *
 *   sentinel  6 13 20 27 34 41 48
 *   row 5     5 12 19 26 33 40 47
 *   ...
 *   row 0     0  7 14 21 28 35 42
 *   column    0  1  2  3  4  5  6
 *
 * A position is stored as two bitboards:
 *   - mask:     the occupied cells;
 *   - position: the stones of the player TO MOVE (the opponent's are position ^ mask).
 * Playing a move only has to switch the point of view (position ^= mask) and add a stone to the
 * column: mask + bottom_mask(col) carries up to the first free cell of the column.
 */
#define COL_BITS (NROWS + 1)

_Static_assert(NCOLS * COL_BITS <= 64, "the board must fit in a 64-bit bitboard");
_Static_assert(NCOLS % 2 == 1, "mirror_key() and center_column() assume an odd number of columns");

/* Bottom cell of every column: sum of 2^(c * COL_BITS) for c < NCOLS (geometric series). */
#define BOTTOM_MASK_ALL (((UINT64_C(1) << (NCOLS * COL_BITS)) - 1) / ((UINT64_C(1) << COL_BITS) - 1))
/* Every cell of the board (no sentinel). */
#define BOARD_MASK (BOTTOM_MASK_ALL * ((UINT64_C(1) << NROWS) - 1))

static inline uint64_t bottom_mask(int col) { return UINT64_C(1) << (col * COL_BITS); }
static inline uint64_t top_mask(int col)    { return UINT64_C(1) << (col * COL_BITS + NROWS - 1); }

typedef struct {
    uint64_t position;   /* stones of the player to move */
    uint64_t mask;       /* occupied cells */
    int nb_half_moves;   /* stones on the board */
} game;

static inline game empty_game(void) {
    return (game){ .position = 0, .mask = 0, .nb_half_moves = 0 };
}

/* 0 for yellow (who plays first), 1 for red. */
static inline int current_player(const game* g) {
    return g->nb_half_moves & 1;
}

/* Column i of the "center first" order (3, 2, 4, 1, 5, 0, 6 for 7 columns): central columns take
   part in more alignments, so they are usually the best moves. */
static inline int center_column(int i) {
    return NCOLS / 2 + (i % 2 ? -(i + 1) / 2 : i / 2);
}

/* ---------------------------------------------------------------------------------------------
   Moves
   --------------------------------------------------------------------------------------------- */

static inline bool is_valid_move(const game* g, int col) {
    return (g->mask & top_mask(col)) == 0;
}

/* Writes into *child the position after the move col (valid) in *g. */
static inline void drop_piece_and_copy(const game* g, game* child, int col) {
    child->position = g->position ^ g->mask;   /* the opponent becomes the player to move */
    child->mask = g->mask | (g->mask + bottom_mask(col));
    child->nb_half_moves = g->nb_half_moves + 1;
}

static inline void drop_piece(game* g, int col) {
    drop_piece_and_copy(g, g, col);
}

/* True if the stones of `stones` contain 4 aligned. For each direction (shift d), m marks the
   stones followed by another one; m & (m >> 2d) then marks the starts of 4 aligned stones. */
static inline bool has_alignment(uint64_t stones) {
    static const int directions[4] = { 1, COL_BITS, COL_BITS - 1, COL_BITS + 1 };   /* | - \ / */
    for (int i = 0; i < 4; i++) {
        uint64_t m = stones & (stones >> directions[i]);
        if (m & (m >> (2 * directions[i]))) return true;
    }
    return false;
}

/* True if the player who has just played (not the one to move) has won. */
static inline bool has_won(const game* g) {
    return has_alignment(g->position ^ g->mask);
}

/* ---------------------------------------------------------------------------------------------
   Threats, used by the solver in every node (hence inline)
   --------------------------------------------------------------------------------------------- */

/* Free cells (playable now or not) that would complete an alignment of 4 for `stones`. For each
   direction, the free cell can be at any of the 4 places of the alignment: after 3 stones, before
   3 stones, or inside, after 2 stones and before 1 (or the opposite). */
static inline uint64_t winning_cells(uint64_t stones, uint64_t mask) {
    uint64_t r = (stones << 1) & (stones << 2) & (stones << 3);   /* vertical: only on top */

    static const int directions[3] = { COL_BITS, COL_BITS - 1, COL_BITS + 1 };   /* - \ / */
    for (int i = 0; i < 3; i++) {
        int d = directions[i];
        uint64_t p = (stones << d) & (stones << 2 * d);   /* 2 stones on one side */
        r |= p & (stones << 3 * d);
        r |= p & (stones >> d);
        p = (stones >> d) & (stones >> 2 * d);            /* 2 stones on the other side */
        r |= p & (stones << d);
        r |= p & (stones >> 3 * d);
    }
    return r & (BOARD_MASK ^ mask);
}

/* Cells where the next stone of each non-full column would land. */
static inline uint64_t possible_moves(const game* g) {
    return (g->mask + BOTTOM_MASK_ALL) & BOARD_MASK;
}

/* True if the player to move can win with this stone. */
static inline bool can_win_now(const game* g) {
    return (winning_cells(g->position, g->mask) & possible_moves(g)) != 0;
}

/* Moves that do not let the opponent win immediately (0 if every move loses):
   - if the opponent has a winning cell we can play, we must play there (if he has two, we lose);
   - we must never play just below one of his winning cells: he would play on top of us. */
static inline uint64_t non_losing_moves(const game* g) {
    uint64_t moves = possible_moves(g);
    uint64_t opponent_wins = winning_cells(g->position ^ g->mask, g->mask);
    uint64_t forced = moves & opponent_wins;
    if (forced) {
        if (forced & (forced - 1)) return 0;   /* more than one bit: two threats, cannot stop both */
        moves = forced;
    }
    return moves & ~(opponent_wins >> 1);
}

/* ---------------------------------------------------------------------------------------------
   Keys
   --------------------------------------------------------------------------------------------- */

/* Unique key of a position, on NCOLS * COL_BITS = 49 bits. In each column, mask + bottom cell is
   the first free cell: adding position gives a number whose highest bit marks the height of the
   column, and whose lower bits are the stones of the player to move. */
static inline uint64_t key_from_game(const game* g) {
    return g->position + g->mask + BOTTOM_MASK_ALL;
}

/* Key of the mirrored position (columns reversed left <-> right). */
static inline uint64_t mirror_key(uint64_t key) {
    const uint64_t column = (UINT64_C(1) << COL_BITS) - 1;
    uint64_t mirrored = key & (column << ((NCOLS / 2) * COL_BITS));   /* the central column stays */

    for (int c = 0; c < NCOLS / 2; c++) {
        int shift = (NCOLS - 1 - 2 * c) * COL_BITS;
        mirrored |= (key & (column << (c * COL_BITS))) << shift;
        mirrored |= (key >> shift) & (column << (c * COL_BITS));
    }
    return mirrored;
}

/* Smallest of the keys of a position and of its mirror: both have the same score, so they can
   share one entry of the transposition table or of the opening book. */
static inline uint64_t canonical_key(uint64_t key) {
    uint64_t mirrored = mirror_key(key);
    return mirrored < key ? mirrored : key;
}

static inline uint64_t canonical_key_from_game(const game* g) {
    return canonical_key(key_from_game(g));
}

/* Position of a key (inverse of key_from_game()). From a canonical key, it can be the mirror of
   the original position: same score. */
game game_from_key(uint64_t key);

/* Builds a position from a sequence of columns numbered from 1 (e.g. "4453"). Returns false if the
   sequence is invalid: unknown column, full column, or a move played after a win. */
bool game_from_sequence(const char* sequence, game* g);

#endif
