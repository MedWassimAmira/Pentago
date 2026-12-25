/* ============================================================================
 * types.h — Structures de données partagées par tout le projet
 * ----------------------------------------------------------------------------
 * Rôle    : définir le vocabulaire commun (plateau, coup, partie, statistiques).
 * Concept : le plateau 6x6 tient dans DEUX entiers de 64 bits, un par joueur.
 * Note    : aucun fichier du moteur n'inclut Raylib ; seule l'interface le fait.
 * ========================================================================== */
#ifndef PENTAGO_TYPES_H
#define PENTAGO_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#define BOARD_SIZE   6
#define CELL_COUNT   36
#define QUAD_COUNT   4
#define ROT_COUNT    8                          /* 4 quadrants x 2 sens        */
#define MAX_MOVES    (CELL_COUNT * ROT_COUNT)   /* 36 x 8 = 288 coups au plus  */
#define FULL_BOARD   0xFFFFFFFFFULL             /* 36 bits à 1                 */

/* Perle joue toujours en premier. La valeur sert d'indice dans stones[]. */
typedef enum { PEARL = 0, OBSIDIAN = 1 } Player;

typedef enum { ROT_CW = 0, ROT_CCW = 1 } RotDir;   /* horaire / antihoraire */

typedef enum {
    RESULT_ONGOING,
    RESULT_PEARL,
    RESULT_OBSIDIAN,
    RESULT_DRAW
} Result;

/* Plateau : bit i = case i, avec i = ligne * 6 + colonne. */
typedef struct {
    uint64_t stones[2];   /* stones[PEARL], stones[OBSIDIAN] */
    Player   side;        /* joueur dont c'est le tour       */
} Board;

/* Un coup complet = une pose + une rotation (4 octets seulement). */
typedef struct {
    uint8_t cell;       /* case de pose : 0..35                             */
    uint8_t quad;       /* quadrant tourné : 0..3                           */
    uint8_t dir;        /* RotDir                                           */
    uint8_t skip_rot;   /* 1 = victoire dès la pose, la rotation est omise  */
} Move;

/* Une ligne de l'historique : tout ce qu'il faut pour annuler ou revoir. */
typedef struct {
    Board before;       /* position avant le coup                           */
    Move  move;
    float eval_pearl;   /* chances de Perle APRÈS le coup, dans [0,1]       */
} HistoryEntry;

typedef struct {
    Board        board;
    Result       result;
    HistoryEntry history[CELL_COUNT];
    int          length;               /* nombre de coups joués */
} GameState;

/* Télémétrie commune aux deux IA, affichée en direct par l'interface. */
#define TOP_MOVES 3
typedef struct {
    uint64_t iterations;               /* MCTS : simulations effectuées     */
    uint64_t nodes;                    /* nœuds créés (MCTS) ou visités (AB)*/
    uint64_t cutoffs;                  /* Alpha-Bêta : coupes bêta          */
    uint64_t tt_hits;                  /* Alpha-Bêta : table utile          */
    int      depth;                    /* profondeur atteinte               */
    double   elapsed_ms;               /* temps de calcul réel              */
    double   nodes_per_sec;
    float    progress;                 /* budget consommé, dans [0,1]       */
    float    winrate;                  /* chances du joueur au trait        */
    int      top_count;
    Move     top_move[TOP_MOVES];
    float    top_winrate[TOP_MOVES];
} AIStats;

static inline Player opponent(Player p) { return p == PEARL ? OBSIDIAN : PEARL; }

#endif
