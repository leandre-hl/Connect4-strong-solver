#include "solver.h"
#include "game.h"
#include "move_ordering.h"
#include "transpositon_tables.h"

#include <stdint.h>
#include <stdlib.h>


solver* solver_new(void) {
    solver* s = malloc(sizeof(*s));
    if (s == NULL) return NULL;

    for (int i = 0; i < NCOLS*NROWS; i++) {
        s->games[i] = malloc(sizeof(*s->games[i]));
        
        if (s->games[i] == NULL) {
            for (int j = 0; j < i; j++) {
                free(s->games[j]);
            }
            free(s);
            return NULL;
        }
    }

    s->table = malloc(sizeof(*s->table));
    if (s->table == NULL || transposition_table_init(s->table)) {
        free(s->table);

        for (int i = 0; i < NCOLS*NROWS; i++) {
            free(s->games[i]);
        }
        free(s);
        return NULL;
    }

    s->node_count = 0;
    return s;
}

void solver_free(solver* s) {
    transposition_table_destroy(s->table);

    for (int i = 0; i < NCOLS*NROWS; i++) {
        free(s->games[i]);
    }
    free(s);
}

int alphabeta(solver* s, game* g, int alpha, int beta, bool weak) {
    s->node_count++;

    /* If game is a draw */
    if (g->nb_half_moves >= NCOLS*NROWS) {  
        return 0;
    }

    /* Check if the position has already been computed */
    uint64_t key = key_from_game(g);
    int score = transposition_table_get(s->table, key);
    if (score != TT_MISSING && score < beta) { /* Score has already been computed and we have a better upper bound */
        beta = score;
        if (alpha >= beta) {
            return beta;
        }
    }


    /* Check for direct winning moves */
    uint64_t winning_positions = compute_winning_positions(g);
    if (winning_positions != 0) {
        for (int col = 0; col < NCOLS; col++) {
            if (!is_valid_move(g, col)) continue;

            uint64_t move = g->mask + bottom_mask[col];

            if (winning_positions & move) {
                if (weak) {     /* Weak solver */
                    score = 1;
                }
                else {          /* Strong solver */
                    int nb_full_moves = (g->nb_half_moves)/2 + 1;
                    int max_moves = (NCOLS * NROWS + 1)/2;
                    int max_score = max_moves + 1;

                    score = max_score - nb_full_moves; 
                }
                
                transposition_table_put(s->table, key, score);
                return score;
            }
        }
    }

    /* Tighten alpha-beta bounds using theoretical score limits */
    int remaining = NCOLS * NROWS - g->nb_half_moves;
    int min_score = -(remaining / 2);
    int max_score = (remaining - 1) / 2;

    if (!weak) {
        if (alpha < min_score) {
            alpha = min_score;
            if (alpha >= beta)
                return alpha;
        }

        if (beta > max_score) {
            beta = max_score;
            if (alpha >= beta)
                return beta;
        }
    }
    
    uint64_t non_losing_moves = possible_non_losing_moves(g);
    
    /* No non losing move : the game is lost */
    if (non_losing_moves == 0) {
        if (weak) return -1;
        return min_score;
    }
    
    
    /* Else explore every non directly losing move */
    game* g_copy;
    
    int cols[NCOLS];
    int nb_moves = get_ordered_moves(g, non_losing_moves, cols);

    for(int i = 0; i < nb_moves; i++) {
        int col = cols[i];
        uint64_t move = g->mask + bottom_mask[col];

        if (!(non_losing_moves & move))
            continue;
        
        g_copy = s->games[g->nb_half_moves];
        drop_piece_and_copy(g, g_copy, col);
        
        score = - alphabeta(s, g_copy, -beta, -alpha, weak);
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                return alpha;
            }
        }
    }

    transposition_table_put(s->table, key, alpha);
    return alpha;
}




int solver_solve(solver* s, game* g, bool weak) {
    s->node_count = 0;

    int min, max;
    if (weak) {     /* Weak solver */
        min = - 1;
        max  = + 1;
    }
    else {          /* Strong solver */
        min = - (NCOLS*NROWS - g->nb_half_moves) / 2;
        max = (NCOLS*NROWS + 1 - g->nb_half_moves) / 2;
    }

    /* Null window search */
    while (min < max) {
        int med = min + (max - min)/2;
        if (med <= 0 && min/2 < med)
            med = min/2;
        else if (med >= 0 && max/2 > med)
            med = max/2;

        int r = alphabeta(s, g, med, med + 1, weak);
        if (r <= med) {
            max = r;
        }
        else {
            min = r;
        }
    }

    return min;
}
