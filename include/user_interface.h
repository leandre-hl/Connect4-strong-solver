#ifndef USER_INTERFACE_H
#define USER_INTERFACE_H

#include "game.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define COLOR_RED     "\033[31m"
#define COLOR_YELLOW  "\033[33m"
#define COLOR_BLUE    "\033[34m"
#define COLOR_RESET   "\033[0m"

void print_player(int player);
void print_board(game* g);

/* Value returned by user_strategy() when the player asks for the solver's scores ('s') */
#define USER_ASKS_SCORES (-1)

/* Reads the player's move (a valid column). If allow_scores is true, the player can also type
   's': USER_ASKS_SCORES is then returned instead of a column. */
int user_strategy(game* g, bool allow_scores);

#endif