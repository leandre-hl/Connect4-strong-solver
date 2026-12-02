#include "solver.h"
#include "game.h"
#include "move_ordering.h"

#include <stdlib.h>


#define MAX_MOVES ((NCOLS * NROWS + 1)/2)
#define MAX_SCORE (MAX_MOVES + 1)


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

    s->node_count = 0;
    return s;
}

void solver_free(solver* s) {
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

    /* Check for direct winning moves */
    uint64_t winning_positions = compute_winning_positions(g);
    if (winning_positions != 0) {
        for (int col = 0; col < NCOLS; col++) {
            if (!is_valid_move(g, col))
                continue;

            uint64_t move = g->mask + bottom_mask[col];

            if (winning_positions & move) {
                int score;      /* Score must be strictly negative because current player is losing */

                if (weak) {     /* Weak solver */
                    score = 1;
                }
                else {          /* Strong solver */
                    int nb_full_moves = (g->nb_half_moves)/2 + 1;

                    score = MAX_SCORE - nb_full_moves; 
                }
                
                return score;
            }
        }
    }
    
    /* Else explore every move */
    int score;
    game* g_copy;

    int moves[NCOLS];
    int nb_moves = get_ordered_moves(g, moves);
    
    for(int i = 0; i < nb_moves; i++) {
        int col = moves[i];
        
        if (is_valid_move(g, col)) {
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
    }

    return alpha;
}




int solver_solve(solver* s, game* g, bool weak) {
    s->node_count = 0;


    int alpha, beta;

    if (weak) {     /* Weak solver */
        alpha = - 1;
        beta  = + 1;
    }
    else {          /* Strong solver */
        alpha = - MAX_MOVES;
        beta  = + MAX_MOVES;
    }

    return alphabeta(s, g, alpha, beta, weak);
}
