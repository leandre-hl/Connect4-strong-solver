/*
 * Command-line solver, following the protocol of Pascal Pons' benchmark
 * (http://blog.gamesolver.org/solving-connect-four/02-test-protocol/):
 *   standard input : one position per line, as the sequence of played columns from 1 (e.g. "4453");
 *   standard output: one line per position, "<position> <score> <explored nodes> <time in µs>".
 * Invalid lines are reported on standard error and skipped.
 *
 * It can also generate the opening book (-b), see usage().
 */

#define _POSIX_C_SOURCE 200809L   /* clock_gettime() is hidden by -std=c11 otherwise */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "game.h"
#include "opening_book.h"
#include "parallel_solver.h"
#include "solver.h"

typedef struct {
    bool weak;
    int nb_threads;
    bool use_book;
    int book_depth;          /* >= 0: generate the book of this depth instead of solving */
    const char* book_path;   /* output of the generation */
} options;

/* Sequential or parallel solver, behind one interface. */
typedef struct {
    solver* seq;
    parallel_solver* par;
} engine;

static void usage(const char* prog) {
    fprintf(stderr,
        "usage: %s [-w] [-j threads] [--no-book] < positions > results\n"
        "       %s -b depth [-o book_file] [-j threads]\n"
        "  -w         weak solver: only the sign of the score (win, draw, loss)\n"
        "  -j N       use N threads (default: 1)\n"
        "  --no-book  do not use the opening book " OPENING_BOOK_DEFAULT_PATH ", even if it exists\n"
        "  -b D       generate the opening book of depth D (default file: " OPENING_BOOK_DEFAULT_PATH ")\n"
        "  -o FILE    with -b: write the book to FILE\n", prog, prog);
}

/* Returns false if the arguments are invalid. */
static bool parse_args(int argc, char** argv, options* opt) {
    *opt = (options){ .nb_threads = 1, .use_book = true, .book_depth = -1, .book_path = OPENING_BOOK_DEFAULT_PATH };
    for (int i = 1; i < argc; i++) {
        bool has_value = i + 1 < argc;
        if (strcmp(argv[i], "-w") == 0) opt->weak = true;
        else if (strcmp(argv[i], "--no-book") == 0) opt->use_book = false;
        else if (strcmp(argv[i], "-j") == 0 && has_value && atoi(argv[i + 1]) >= 1) opt->nb_threads = atoi(argv[++i]);
        else if (strcmp(argv[i], "-b") == 0 && has_value && atoi(argv[i + 1]) >= 0) opt->book_depth = atoi(argv[++i]);
        else if (strcmp(argv[i], "-o") == 0 && has_value) opt->book_path = argv[++i];
        else return false;
    }
    return true;
}

/* Current time in whole microseconds (the same unit and truncation as the blog's benchmark). */
static unsigned long long now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000ULL + (unsigned long long)ts.tv_nsec / 1000ULL;
}

static int engine_solve(engine* e, game* g, bool weak, unsigned long long* nodes) {
    if (e->par != NULL) {
        int score = parallel_solver_solve(e->par, g, weak);
        *nodes = parallel_solver_node_count(e->par);
        return score;
    }
    int score = solver_solve(e->seq, g, weak);
    *nodes = e->seq->node_count;
    return score;
}

/* Reads one line of stdin into line, without its end of line. Returns false at the end of the
   input; *ok is false if the line was too long (the rest of it is skipped). */
static bool read_line(char* line, size_t size, bool* ok) {
    if (fgets(line, (int)size, stdin) == NULL) return false;
    size_t len = strcspn(line, "\r\n");
    *ok = line[len] != '\0' || feof(stdin);
    if (!*ok) {
        int c;
        while ((c = getchar()) != '\n' && c != EOF) {}
    }
    line[len] = '\0';
    return true;
}

/* Solves every position of stdin and prints the results. */
static void solve_positions(engine* e, bool weak) {
    /* Line buffered: results already printed are not lost if the process is killed (timeout) */
    setvbuf(stdout, NULL, _IOLBF, 0);

    char line[256];
    bool ok;
    for (long line_number = 1; read_line(line, sizeof line, &ok); line_number++) {
        if (!ok) {
            fprintf(stderr, "Line %ld: line too long\n", line_number);
            continue;
        }
        if (line[0] == '\0') continue;   /* an empty line is skipped, not read as the empty board */

        /* The score is only defined for a non final position */
        game g;
        if (!game_from_sequence(line, &g) || has_won(&g)) {
            fprintf(stderr, "Line %ld: invalid position \"%s\"\n", line_number, line);
            continue;
        }

        unsigned long long nodes, start = now_us();
        int score = engine_solve(e, &g, weak, &nodes);
        printf("%s %d %llu %llu\n", line, score, nodes, now_us() - start);
    }
}

int main(int argc, char** argv) {
    options opt;
    if (!parse_args(argc, argv, &opt)) {
        usage(argv[0]);
        return 2;
    }
    if (opt.book_depth >= 0) return opening_book_generate(opt.book_path, opt.book_depth, opt.nb_threads) == 0 ? 0 : 1;

    /* Created once for the whole run: the transposition table is allocated only once */
    engine e = { NULL, NULL };
    if (opt.nb_threads > 1) e.par = parallel_solver_new(opt.nb_threads);
    else e.seq = solver_new();
    if (e.seq == NULL && e.par == NULL) {
        fprintf(stderr, "not enough memory\n");
        return 1;
    }

    opening_book* book = opt.use_book ? opening_book_load(OPENING_BOOK_DEFAULT_PATH) : NULL;
    if (book != NULL) {
        fprintf(stderr, "opening book: positions with up to %d stones (--no-book to disable)\n", book->depth);
        if (e.par != NULL) parallel_solver_set_book(e.par, book);
        else e.seq->book = book;
    }

    solve_positions(&e, opt.weak);

    solver_free(e.seq);
    parallel_solver_free(e.par);
    opening_book_free(book);
    return 0;
}
