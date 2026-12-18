#ifndef USER_INTERFACE_H
#define USER_INTERFACE_H

#include <stdbool.h>

#include "game.h"

#define COLOR_RED     "\033[31m"
#define COLOR_YELLOW  "\033[33m"
#define COLOR_BLUE    "\033[34m"
#define COLOR_RESET   "\033[0m"

/* Player 0 (yellow) or 1 (red), in color. */
void print_player(int player);
void print_board(const game* g);

#define USER_ASKS_SCORES (-1)   /* returned by read_user_move() when the player types 's' */

/* Reads the player's move on stdin until it is a valid column. If allow_scores is true, the player
   can also type 's': USER_ASKS_SCORES is then returned. Exits the program at the end of the input. */
int read_user_move(const game* g, bool allow_scores);

#endif
