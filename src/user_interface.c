#include "user_interface.h"

#include <stdio.h>
#include <stdlib.h>

void print_player(int player) {
    if (player == 0) printf(COLOR_YELLOW "YELLOW" COLOR_RESET);
    else printf(COLOR_RED "RED" COLOR_RESET);
}

/* The cell (row, col) as printed: an empty dot, or a colored stone. */
static const char* cell_string(const game* g, int row, int col) {
    uint64_t bit = UINT64_C(1) << (row + col * COL_BITS);
    if (!(g->mask & bit)) return "·";

    /* position holds the stones of the player to move: yellow's if an even number was played */
    uint64_t yellow = current_player(g) == 0 ? g->position : g->position ^ g->mask;
    return (yellow & bit) ? COLOR_YELLOW "●" COLOR_RESET : COLOR_RED "●" COLOR_RESET;
}

void print_board(const game* g) {
    printf("\n");
    for (int row = NROWS - 1; row >= 0; row--) {
        printf("  ");
        for (int col = 0; col < NCOLS; col++) printf(COLOR_BLUE "|" COLOR_RESET " %s ", cell_string(g, row, col));
        printf(COLOR_BLUE "|  " COLOR_RESET "%d", row);

        if (row == 1) printf("   Number of half moves played : %d", g->nb_half_moves);
        if (row == 0) {
            printf("   Player to move : ");
            print_player(current_player(g));
        }
        printf("\n");
    }

    printf("  ");
    for (int col = 0; col < NCOLS; col++) printf(COLOR_BLUE "+---" COLOR_RESET);
    printf(COLOR_BLUE "+\n" COLOR_RESET "   ");
    for (int col = 0; col < NCOLS; col++) printf(" %d  ", col);
    printf("\n\n");
}

int read_user_move(const game* g, bool allow_scores) {
    for (;;) {
        if (allow_scores) printf("  Enter your move (0-%d), or 's' to see the solver's scores : ", NCOLS - 1);
        else printf("  Enter your move (0-%d) : ", NCOLS - 1);

        int input = getchar();
        if (input == EOF) {   /* end of input (Ctrl-D): quit instead of looping forever */
            printf("\n");
            exit(EXIT_SUCCESS);
        }
        if (input != '\n') {   /* drop the rest of the line */
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
        }

        if (allow_scores && (input == 's' || input == 'S')) return USER_ASKS_SCORES;
        if (input >= '0' && input < '0' + NCOLS && is_valid_move(g, input - '0')) return input - '0';
        printf("  Invalid input\n");
    }
}
