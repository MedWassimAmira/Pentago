/* ============================================================================
 * benchmark.h — Arène IA contre IA et export CSV
 * ----------------------------------------------------------------------------
 * Rôle    : faire jouer N parties entre deux agents, à armes égales.
 * Équité  : chaque ouverture (2 coups tirés au hasard) est jouée deux fois,
 *           couleurs inversées. Sans cela, l'Alpha-Bêta étant presque
 *           déterministe, on rejouerait toujours la même partie.
 * Sorties : statistiques en mémoire et benchmark_pentago.csv (une ligne/partie).
 * ========================================================================== */
#ifndef PENTAGO_BENCHMARK_H
#define PENTAGO_BENCHMARK_H

#include "agent.h"

#define ARENA_MAX_GAMES     500
#define ARENA_OPENING_PLIES 2
#define ARENA_CSV_FILE      "benchmark_pentago.csv"

/* Cumul des mesures d'un agent (sur une partie ou sur tout le tournoi). */
typedef struct {
    int      moves;
    double   total_ms;
    uint64_t work;           /* simulations (MCTS) ou nœuds visités (AB)    */
    uint64_t depth_sum;
    uint64_t cutoffs, tt_hits;
} AgentTally;

typedef struct {
    int        pearl_agent;  /* 0 ou 1 : qui joue Perle ?                   */
    int        winner;       /* 0, 1 ou -1 pour un nul                      */
    int        plies;
    AgentTally tally[2];
} GameRecord;

typedef struct {
    Agent      agents[2];
    int        games_total, games_done;
    int        wins[2], draws;
    AgentTally tally[2];     /* cumul du tournoi                            */
    GameRecord records[ARENA_MAX_GAMES];

    GameState  game;         /* partie en cours                             */
    bool       thinking;
    uint64_t   seed;
} Arena;

/* Deux agents à budget de temps identique. */
AgentConfig arena_mcts_config(double budget_ms);
AgentConfig arena_alphabeta_config(double budget_ms);

bool arena_create(Arena *a, AgentConfig first, AgentConfig second,
                  int games, uint64_t seed);
void arena_destroy(Arena *a);
int  arena_current_agent(const Arena *a);         /* agent au trait         */
bool arena_think(Arena *a, double slice_ms, Move *out);  /* true = coup prêt */
bool arena_commit(Arena *a, Move m);              /* true = partie terminée */
bool arena_finished(const Arena *a);

double tally_ms_per_move(const AgentTally *t);
double tally_work_per_sec(const AgentTally *t);
double tally_depth(const AgentTally *t);

bool arena_write_csv(const Arena *a, const char *path);

/* Mode console : renvoie le code de sortie du programme. */
int  benchmark_run(int games, double budget_ms);

#endif
