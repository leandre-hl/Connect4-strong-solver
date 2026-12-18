#ifndef OPENING_BOOK_H
#define OPENING_BOOK_H

#include <stddef.h>
#include <stdint.h>

#include "game.h"

/*
 * Opening book: the exact score of EVERY non final position with at most `depth` stones (a
 * position and its mirror are stored once). The first moves are by far the most expensive to
 * solve; with a book, the solver and the AI answer them without any search.
 *
 * Stored as a sorted array of 64-bit words, each one holding the 49-bit canonical key and the
 * score (7 bits), searched by binary search. Depth 7 (the default): 38,203 positions, 299 KB.
 */

#define OPENING_BOOK_DEFAULT_PATH "opening_book.bin"
#define OPENING_BOOK_MISSING (-128)   /* score of a position that is not in the book */

typedef struct {
    int depth;
    size_t count;
    uint64_t* entries;   /* sorted: (canonical key << 7) | (score + 64) */
} opening_book;

/* Loads a book written by opening_book_generate(). Returns NULL if the file does not exist, or is
   invalid (an error message is then printed). */
opening_book* opening_book_load(const char* path);
void opening_book_free(opening_book* book);

/* Score of g (point of view of the player to move), or OPENING_BOOK_MISSING if g is not in the
   book (more than book->depth stones, or a final position). book may be NULL. */
int opening_book_get(const opening_book* book, const game* g);

/* Same, for a canonical key already computed, of a position with at most book->depth stones. */
int opening_book_get_key(const opening_book* book, uint64_t canonical_key);

/* Builds the book of the given depth with nb_threads threads and saves it to path. The file only
   appears once everything is computed. Progress is printed on stderr. Returns 0 on success. */
int opening_book_generate(const char* path, int depth, int nb_threads);

#endif
