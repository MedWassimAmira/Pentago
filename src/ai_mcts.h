/* ============================================================================
 * ai_mcts.h — Recherche arborescente Monte-Carlo (MCTS + UCB1)
 * ----------------------------------------------------------------------------
 * Rôle    : IA principale. Elle estime un coup en simulant des milliers de
 *           fins de partie, et approfondit surtout les coups prometteurs.
 * Entrées : une position et des réglages (temps, itérations, exploration).
 * Sorties : meilleur coup, télémétrie et carte de chaleur des 36 cases.
 * Mémoire : une arène de nœuds allouée une seule fois, aucun malloc ensuite.
 * ========================================================================== */
#ifndef PENTAGO_AI_MCTS_H
#define PENTAGO_AI_MCTS_H

#include "types.h"

typedef struct {
    double   budget_ms;        /* temps de réflexion maximal                 */
    uint64_t max_iterations;   /* 0 = pas de limite                          */
    float    exploration;      /* constante c de UCB1 (1,1 à 1,414)          */
    bool     use_heuristic;    /* tri heuristique + élargissement progressif */
} MctsConfig;

/* Issue prouvée d'un nœud, vue par le joueur qui vient d'y jouer. */
typedef enum { PROOF_NONE, PROOF_WIN, PROOF_LOSS, PROOF_DRAW } Proof;

/* 24 octets : les enfants d'un nœud sont contigus dans l'arène. */
typedef struct {
    float    wins;             /* somme des gains du joueur qui vient de jouer */
    uint32_t visits;
    int32_t  first_child;      /* indice dans l'arène                          */
    uint16_t child_count;
    uint8_t  proof;            /* Proof                                        */
    float    prior;            /* avis de l'heuristique, dans [0,1]            */
    Move     move;             /* coup qui mène à ce nœud                      */
} MctsNode;

typedef struct {
    MctsNode *pool;            /* arène pré-allouée                          */
    int32_t   capacity, used;
    MctsConfig cfg;
    Board     root;
    int32_t   raw_child[CELL_COUNT][ROT_COUNT];  /* coup brut -> enfant      */
    double    spent_ms;
    bool      done;
    uint64_t  rng;
    AIStats   stats;
} Mcts;

/* Carte de chaleur : ce que vaut chaque case pour le joueur au trait. */
typedef struct {
    float winrate[CELL_COUNT];           /* -1 = case occupée ou inconnue   */
    Move  best_move[CELL_COUNT];         /* meilleure rotation associée     */
} Heatmap;

bool mcts_create(Mcts *m, int32_t capacity, uint64_t seed);
void mcts_destroy(Mcts *m);
void mcts_begin(Mcts *m, const Board *root, MctsConfig cfg);
bool mcts_step(Mcts *m, double slice_ms);           /* true = terminé       */
Move mcts_best_move(const Mcts *m);
/* Prolonge une recherche terminée (sans effet si l'issue est prouvée). */
void mcts_extend(Mcts *m, double new_budget_ms);
/* Taux de victoire estimé d'un coup précis, ou -1 s'il n'a pas été exploré. */
float mcts_move_winrate(const Mcts *m, Move move);
void mcts_heatmap(const Mcts *m, Heatmap *out);

#endif
