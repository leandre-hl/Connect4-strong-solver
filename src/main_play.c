#define _POSIX_C_SOURCE 200809L   /* clock_gettime() is hidden by -std=c11 otherwise */
#include "game.h"
#include "user_interface.h"
#include "ai_player.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void usage(const char* prog) {
    fprintf(stderr,
        "usage: %s [--ai [--second] [--exact] [-j threads]]\n"
        "  (no option)  two human players\n"
        "  --ai         play against the solver (you are YELLOW and play first); on your turn,\n"
        "               type 's' instead of a column to see the solver's scores of your moves\n"
        "  --second     with --ai: the solver plays first, you are RED\n"
        "  --exact      with --ai: show the exact score of every move (slower: by default, only\n"
        "               the chosen move is solved exactly, the others get an upper bound)\n"
        "  -j N         with --ai: let the solver use N threads\n", prog);
}

static void print_ai_scores(const int scores[NCOLS], const bool exact[NCOLS], int chosen, bool all_exact) {
    if (all_exact) printf("  Solver evaluation (exact score, > 0 wins, < 0 loses):\n  ");
    else printf("  Solver evaluation (> 0 wins, < 0 loses; \u2264: upper bound of a move that is not better):\n  ");
    for (int col = 0; col < NCOLS; col++) {
        if (scores[col] == AI_INVALID_MOVE) printf("  .   ");
        else if (col == chosen) printf("[%+3d] ", scores[col]);
        else if (!exact[col]) printf("\u2264%+3d  ", scores[col]);
        else printf(" %+3d  ", scores[col]);
    }
    printf("\n");
}

/* Runs the solver on g, prints its evaluation of every move and returns the best one. Used both
   for the solver's own moves and when the player asks for the scores ('s'). */
static int evaluate_and_print(ai_player* ai, game* g, bool all_exact) {
    int scores[NCOLS];
    bool exact[NCOLS];
    printf("  Solver is thinking (the first moves can take a long time)...\n");
    fflush(stdout);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int col = ai_best_move(ai, g, all_exact, scores, exact);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double seconds = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    print_ai_scores(scores, exact, col, all_exact);
    printf("  Best move: column %d (%.1f s)\n", col, seconds);
    return col;
}

int main(int argc, char** argv) {
    bool vs_ai = false, ai_first = false, all_exact = false;
    int nb_threads = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ai") == 0) vs_ai = true;
        else if (strcmp(argv[i], "--second") == 0) ai_first = true;
        else if (strcmp(argv[i], "--exact") == 0) all_exact = true;
        else if (strcmp(argv[i], "-j") == 0 && i + 1 < argc && atoi(argv[i + 1]) >= 1) nb_threads = atoi(argv[++i]);
        else { usage(argv[0]); return 2; }
    }
    if (!vs_ai && (ai_first || all_exact || nb_threads != 1)) { usage(argv[0]); return 2; }

    ai_player* ai = NULL;
    if (vs_ai) {
        ai = ai_player_new(nb_threads);
        if (ai == NULL) {
            fprintf(stderr, "not enough memory\n");
            return 1;
        }
    }

    game* g = init_game();
    int ai_color = ai_first ? 0 : 1;   /* 0 = yellow (first player), 1 = red */

    /* Until a win or a full board. */
    while (!has_won(g) && g->nb_half_moves < NROWS * NCOLS) {
        print_board(g);

        if (vs_ai && g->curr_player == ai_color) {
            int col = evaluate_and_print(ai, g, all_exact);
            printf("  Solver plays column %d\n", col);
            drop_piece(g, col);
        }
        else {
            int col;
            /* Against the solver, the player may ask for its scores ('s') before choosing */
            while ((col = user_strategy(g, vs_ai)) == USER_ASKS_SCORES) {
                evaluate_and_print(ai, g, all_exact);
            }
            drop_piece(g, col);
        }
    }

    print_board(g);
    if (has_won(g)) {
        printf(COLOR_BLUE "  ===== " COLOR_RESET);
        print_player(1 - g->curr_player);
        printf(" WINS !" COLOR_BLUE " =====\n\n" COLOR_RESET);
    } else {
        printf(COLOR_BLUE "  ===== DRAW =====\n\n" COLOR_RESET);
    }

    free_game(g);
    ai_player_free(ai);
    return 0;
}
