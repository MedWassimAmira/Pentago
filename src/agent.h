/* ============================================================================
 * agent.h — Un « joueur artificiel » prêt à l'emploi
 * ----------------------------------------------------------------------------
 * Rôle    : masquer le moteur utilisé (hasard, Alpha-Bêta, MCTS) derrière une
 *           interface unique, et définir les 4 niveaux de difficulté.
 * Usage   : agent_begin() puis agent_step() à chaque image jusqu'à `true`.
 * ========================================================================== */
#ifndef PENTAGO_AGENT_H
#define PENTAGO_AGENT_H

#include "ai_alphabeta.h"
#include "ai_mcts.h"

typedef enum { ENGINE_RANDOM, ENGINE_ALPHABETA, ENGINE_MCTS } EngineKind;

typedef enum { LEVEL_NOVICE, LEVEL_TACTIC, LEVEL_STRATEGIST, LEVEL_MASTER,
               LEVEL_COUNT } Level;

typedef struct {
    const char *name;
    EngineKind  engine;
    double      budget_ms;
    int         max_depth;      /* Alpha-Bêta seulement                     */
    int         multi_pv;       /* Alpha-Bêta : coups évalués exactement    */
    float       exploration;    /* MCTS seulement                           */
    bool        use_heuristic;  /* MCTS seulement                           */
} AgentConfig;

typedef struct {
    AgentConfig cfg;
    AlphaBeta   ab;
    Mcts        mcts;
    Move        best;
    bool        done;
    uint64_t    rng;
    AIStats     stats;
} Agent;

extern const AgentConfig LEVELS[LEVEL_COUNT];

bool agent_create(Agent *a, AgentConfig cfg, uint64_t seed);
void agent_destroy(Agent *a);
void agent_begin(Agent *a, const Board *b);
bool agent_step(Agent *a, double slice_ms);      /* true : a->best est prêt */

/* Phrase en français expliquant l'intérêt d'un coup (bouton « Indice »). */
void agent_explain(const Board *b, Move m, char *buf, size_t size);

#endif
