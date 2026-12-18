/*
 * Connect 4 in the terminal: two human players, or a human against the solver (--ai).
 */

#define _POSIX_C_SOURCE 200809L   /* clock_gettime() and sysconf() are hidden by -std=c11 otherwise */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "ai_player.h"
#include "game.h"
#include "opening_book.h"
#include "user_interface.h"

typedef struct {
    bool vs_ai;
    bool ai_first;
    bool all_exact;
    bool ai_option;   /* an option that only makes sense with --ai was given */
    ai_config ai;
} options;

static void usage(const char* prog) {
    fprintf(stderr,
        "usage: %s [--ai [--second] [--exact] [-w] [--no-book] [-j threads]]\n"
        "  (no option)  two human players\n"
        "  --ai         play against the solver (you are YELLOW and play first); on your turn,\n"
        "               type 's' instead of a column to see the solver's scores of your moves\n"
        "  --second     with --ai: the solver plays first, you are RED\n"
        "  --exact      with --ai: show the exact score of every move (slower: by default, only\n"
        "               the chosen move is solved exactly, the others get an upper bound)\n"
        "  -w           with --ai: weak solver, scores are only +1 (win), 0 (draw), -1 (loss);\n"
        "               much faster, but the solver no longer prefers the quickest win\n"
        "  --no-book    with --ai: do not use the opening book " OPENING_BOOK_DEFAULT_PATH "\n"
        "  -j N         with --ai: let the solver use N threads (default: number of cores)\n", prog);
}

static int number_of_cores(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n >= 1 ? (int)n : 1;
}

/* Returns false if the arguments are invalid. */
static bool parse_args(int argc, char** argv, options* opt) {
    *opt = (options){ .ai = { .nb_threads = number_of_cores(), .use_book = true, .weak = false } };
    for (int i = 1; i < argc; i++) {
        bool ai_option = true;
        if (strcmp(argv[i], "--ai") == 0) { opt->vs_ai = true; ai_option = false; }
        else if (strcmp(argv[i], "--second") == 0) opt->ai_first = true;
        else if (strcmp(argv[i], "--exact") == 0) opt->all_exact = true;
        else if (strcmp(argv[i], "-w") == 0) opt->ai.weak = true;
        else if (strcmp(argv[i], "--no-book") == 0) opt->ai.use_book = false;
        else if (strcmp(argv[i], "-j") == 0 && i + 1 < argc && atoi(argv[i + 1]) >= 1) opt->ai.nb_threads = atoi(argv[++i]);
        else return false;
        opt->ai_option |= ai_option;
    }
    return opt->vs_ai || !opt->ai_option;
}

static void print_ai_scores(const int scores[NCOLS], const bool exact[NCOLS], int chosen, bool all_exact, bool weak) {
    if (weak) printf("  Solver evaluation (weak: +1 wins, 0 draw, -1 loses%s):\n  ", all_exact ? "" : "; ≤: upper bound");
    else if (all_exact) printf("  Solver evaluation (exact score, > 0 wins, < 0 loses):\n  ");
    else printf("  Solver evaluation (> 0 wins, < 0 loses; ≤: upper bound of a move that is not better):\n  ");
    for (int col = 0; col < NCOLS; col++) {
        if (scores[col] == AI_INVALID_MOVE) printf("  .   ");
        else if (col == chosen) printf("[%+3d] ", scores[col]);
        else if (!exact[col]) printf("≤%+3d  ", scores[col]);
        else printf(" %+3d  ", scores[col]);
    }
    printf("\n");
}

/* Runs the solver on g, prints its evaluation of every move and returns the best one. Used both
   for the solver's own moves and when the player asks for the scores ('s'). */
static int evaluate_and_print(ai_player* ai, const game* g, const options* opt) {
    int scores[NCOLS];
    bool exact[NCOLS];
    printf("  Solver is thinking...\n");
    fflush(stdout);

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int col = ai_best_move(ai, g, opt->all_exact, scores, exact);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double seconds = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    print_ai_scores(scores, exact, col, opt->all_exact, opt->ai.weak);
    printf("  Best move: column %d (%.1f s)\n", col, seconds);
    return col;
}

/* Move of the human player. Against the solver, they may first ask for its scores ('s'). */
static int human_move(ai_player* ai, const game* g, const options* opt) {
    int col;
    while ((col = read_user_move(g, ai != NULL)) == USER_ASKS_SCORES) evaluate_and_print(ai, g, opt);
    return col;
}

static void print_result(const game* g) {
    print_board(g);
    if (has_won(g)) {
        printf(COLOR_BLUE "  ===== " COLOR_RESET);
        print_player(1 - current_player(g));   /* the player who has just played */
        printf(" WINS !" COLOR_BLUE " =====\n\n" COLOR_RESET);
    }
    else {
        printf(COLOR_BLUE "  ===== DRAW =====\n\n" COLOR_RESET);
    }
}

/* Plays until a win or a full board. ai is NULL for two human players. */
static void play(ai_player* ai, const options* opt) {
    game g = empty_game();
    int ai_color = opt->ai_first ? 0 : 1;

    while (!has_won(&g) && g.nb_half_moves < NB_CELLS) {
        print_board(&g);
        int col;
        if (ai != NULL && current_player(&g) == ai_color) {
            col = evaluate_and_print(ai, &g, opt);
            printf("  Solver plays column %d\n", col);
        }
        else {
            col = human_move(ai, &g, opt);
        }
        drop_piece(&g, col);
    }
    print_result(&g);
}

int main(int argc, char** argv) {
    options opt;
    if (!parse_args(argc, argv, &opt)) {
        usage(argv[0]);
        return 2;
    }

    ai_player* ai = NULL;
    if (opt.vs_ai) {
        ai = ai_player_new(&opt.ai);
        if (ai == NULL) {
            fprintf(stderr, "not enough memory\n");
            return 1;
        }
        printf("  Solver: %s, %d thread%s\n", opt.ai.weak ? "weak" : "strong", opt.ai.nb_threads, opt.ai.nb_threads > 1 ? "s" : "");
        if (ai_player_book_depth(ai) >= 0)
            printf("  Opening book loaded: positions with up to %d stones are solved instantly\n", ai_player_book_depth(ai));
        else if (opt.ai.use_book)
            printf("  No opening book (" OPENING_BOOK_DEFAULT_PATH "): the first moves can be slow (see make book)\n");
        else
            printf("  Opening book disabled (--no-book): the first moves can be slow\n");
    }

    play(ai, &opt);
    ai_player_free(ai);
    return 0;
}
