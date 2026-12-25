/* ============================================================================
 * ai_alphabeta.h — Negamax + élagage Alpha-Bêta + approfondissement itératif
 * ----------------------------------------------------------------------------
 * Rôle    : IA « classique », comparée au MCTS dans l'arène.
 * Entrées : une position, une profondeur maximale et un budget en ms.
 * Sorties : le meilleur coup et la télémétrie (AIStats).
 * Usage   : ab_begin() puis ab_step() jusqu'à ce qu'elle renvoie true. La
 *           recherche se découpe ainsi en tranches et l'interface reste fluide.
 * ========================================================================== */
#ifndef PENTAGO_AI_ALPHABETA_H
#define PENTAGO_AI_ALPHABETA_H

#include "types.h"
#include "zobrist.h"

#define SCORE_WIN    1000000             /* victoire ; moins 1 par demi-coup */
#define SCORE_MATE   (SCORE_WIN - 100)   /* au-delà : issue forcée connue    */
#define SCORE_INF    (SCORE_WIN + 1)

#define AB_MAX_PLY   (CELL_COUNT + 2)

/* État d'un étage de la récursion. Conservé hors de la pile d'appels, il
 * permet de suspendre la recherche puis de la reprendre exactement au même
 * endroit à l'image suivante, sans thread. */
typedef struct {
    bool active;                         /* étage suspendu, à reprendre ?    */
    Move moves[MAX_MOVES];
    int  order[MAX_MOVES];               /* note de tri de chaque coup       */
    int  count, index;
    int  alpha, alpha0, best;
    Move best_move;
} AbFrame;

typedef struct {
    TransTable tt;
    AbFrame    frames[AB_MAX_PLY];

    /* État de la racine, conservé entre deux tranches de calcul. */
    Board    root;
    Move     moves[MAX_MOVES];           /* triés du meilleur au pire        */
    int      scores[MAX_MOVES];
    int      count;                      /* nombre de coups à la racine      */
    int      index;                      /* prochain coup à analyser         */
    int      depth;                      /* profondeur de l'itération        */

    int      max_depth;
    int      multi_pv;                   /* nombre de coups au score exact   */
    double   budget_ms, spent_ms;
    double   slice_end;                  /* fin de la tranche en cours       */
    bool     paused, done;
    uint64_t rng;
    AIStats  stats;
} AlphaBeta;

bool  ab_create(AlphaBeta *ab, int tt_log2_size, uint64_t seed);
void  ab_destroy(AlphaBeta *ab);
void  ab_begin(AlphaBeta *ab, const Board *root, int max_depth,
               double budget_ms, int multi_pv);
bool  ab_step(AlphaBeta *ab, double slice_ms);      /* true = terminé       */
Move  ab_best_move(const AlphaBeta *ab);

/* Heuristique statique, du point de vue du joueur au trait. */
int   evaluate_board(const Board *b);
/* Convertit un score en probabilité de victoire (courbe logistique). */
float score_to_winrate(int score);

#endif
