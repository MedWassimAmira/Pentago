/* ============================================================================
 * benchmark.c — Arène IA contre IA et export CSV
 * ----------------------------------------------------------------------------
 * L'arène est une machine à états : arena_think() réfléchit par tranches,
 * arena_commit() joue le coup. La console et l'interface partagent ce code.
 * ========================================================================== */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "benchmark.h"
#include "rules.h"

AgentConfig arena_mcts_config(double budget_ms)
{
    return (AgentConfig){ .name = "MCTS", .engine = ENGINE_MCTS,
                          .budget_ms = budget_ms, .exploration = 0.25f,
                          .use_heuristic = true };
}

AgentConfig arena_alphabeta_config(double budget_ms)
{
    return (AgentConfig){ .name = "AlphaBeta", .engine = ENGINE_ALPHABETA,
                          .budget_ms = budget_ms, .max_depth = 12, .multi_pv = 1 };
}

/* Prépare la partie suivante. Les parties 2k et 2k+1 partagent la même
 * ouverture : leur graine ne dépend que de k. */
static void start_next_game(Arena *a)
{
    uint64_t opening = a->seed + (uint64_t)(a->games_done / 2) * 7919u;
    uint64_t rng = splitmix64(&opening) | 1;

    game_reset(&a->game, board_empty());
    for (int i = 0; i < ARENA_OPENING_PLIES; i++) {
        Move moves[MAX_MOVES];
        const int n = rules_generate(&a->game.board, moves, true);
        game_play(&a->game, moves[rng_below(&rng, (uint32_t)n)], 0.5f);
    }
    a->records[a->games_done] = (GameRecord){ .pearl_agent = a->games_done % 2 };
    a->thinking = false;
}

bool arena_create(Arena *a, AgentConfig first, AgentConfig second,
                  int games, uint64_t seed)
{
    a->games_total = games < 1 ? 1 : games > ARENA_MAX_GAMES ? ARENA_MAX_GAMES : games;
    a->games_done  = 0;
    a->wins[0] = a->wins[1] = a->draws = 0;
    a->tally[0] = a->tally[1] = (AgentTally){ 0 };
    a->seed = seed;
    const bool ok0 = agent_create(&a->agents[0], first, seed + 1);
    const bool ok1 = agent_create(&a->agents[1], second, seed + 2);
    if (!ok0 || !ok1) { arena_destroy(a); return false; }
    start_next_game(a);
    return true;
}

void arena_destroy(Arena *a)
{
    agent_destroy(&a->agents[0]);
    agent_destroy(&a->agents[1]);
}

bool arena_finished(const Arena *a) { return a->games_done >= a->games_total; }

int arena_current_agent(const Arena *a)
{
    const int pearl = a->games_done % 2;
    return a->game.board.side == PEARL ? pearl : 1 - pearl;
}

bool arena_think(Arena *a, double slice_ms, Move *out)
{
    Agent *agent = &a->agents[arena_current_agent(a)];
    if (!a->thinking) {
        agent_begin(agent, &a->game.board);
        a->thinking = true;
    }
    if (!agent_step(agent, slice_ms)) return false;
    *out = agent->best;
    return true;
}

static void tally_add(AgentTally *t, const Agent *agent)
{
    const AIStats *s = &agent->stats;
    t->moves++;
    t->total_ms  += s->elapsed_ms;
    t->work      += agent->cfg.engine == ENGINE_MCTS ? s->iterations : s->nodes;
    t->depth_sum += (uint64_t)s->depth;
    t->cutoffs   += s->cutoffs;
    t->tt_hits   += s->tt_hits;
}

bool arena_commit(Arena *a, Move m)
{
    const int    who = arena_current_agent(a);
    const Player side = a->game.board.side;
    GameRecord  *rec = &a->records[a->games_done];
    const float  w = a->agents[who].stats.winrate;

    tally_add(&rec->tally[who], &a->agents[who]);
    tally_add(&a->tally[who],   &a->agents[who]);
    game_play(&a->game, m, side == PEARL ? w : 1.0f - w);
    a->thinking = false;
    if (a->game.result == RESULT_ONGOING) return false;

    rec->plies = a->game.length;
    if (a->game.result == RESULT_DRAW) {
        rec->winner = -1;
        a->draws++;
    } else {
        rec->winner = a->game.result == RESULT_PEARL ? rec->pearl_agent
                                                     : 1 - rec->pearl_agent;
        a->wins[rec->winner]++;
    }
    a->games_done++;
    if (!arena_finished(a)) start_next_game(a);
    return true;
}

/* ---------------------------------------------------------------------------
 * Moyennes et export
 * ------------------------------------------------------------------------- */
double tally_ms_per_move(const AgentTally *t)
{
    return t->moves ? t->total_ms / t->moves : 0;
}
double tally_work_per_sec(const AgentTally *t)
{
    return t->total_ms > 0 ? (double)t->work * 1000.0 / t->total_ms : 0;
}
double tally_depth(const AgentTally *t)
{
    return t->moves ? (double)t->depth_sum / t->moves : 0;
}

bool arena_write_csv(const Arena *a, const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return false;

    fprintf(f, "partie,moteur_a,moteur_b,perle,vainqueur,demi_coups,"
               "a_ms_par_coup,a_noeuds_par_s,a_profondeur,"
               "b_ms_par_coup,b_noeuds_par_s,b_profondeur,b_coupes,b_tt_hits\n");
    for (int i = 0; i < a->games_done; i++) {
        const GameRecord *r = &a->records[i];
        const AgentTally *ta = &r->tally[0], *tb = &r->tally[1];
        fprintf(f, "%d,%s,%s,%s,%s,%d,%.1f,%.0f,%.2f,%.1f,%.0f,%.2f,%llu,%llu\n",
                i + 1, a->agents[0].cfg.name, a->agents[1].cfg.name,
                a->agents[r->pearl_agent].cfg.name,
                r->winner < 0 ? "nul" : a->agents[r->winner].cfg.name, r->plies,
                tally_ms_per_move(ta), tally_work_per_sec(ta), tally_depth(ta),
                tally_ms_per_move(tb), tally_work_per_sec(tb), tally_depth(tb),
                (unsigned long long)tb->cutoffs, (unsigned long long)tb->tt_hits);
    }
    return fclose(f) == 0;
}

/* Intervalle de confiance à 95 % (Wilson) : avec peu de parties, un score brut
 * est trompeur ; l'intervalle rappelle ce que l'on sait vraiment. */
static void wilson_interval(double p, int n, double *low, double *high)
{
    const double z = 1.96, z2 = z * z;
    const double center = p + z2 / (2 * n);
    const double spread = z * sqrt(p * (1 - p) / n + z2 / (4.0 * n * n));
    *low  = (center - spread) / (1 + z2 / n);
    *high = (center + spread) / (1 + z2 / n);
}

static void print_agent(const Arena *a, int i)
{
    const AgentTally *t = &a->tally[i];
    printf("  %-10s %3d victoires | %7.1f ms/coup | %9.0f %s/s | profondeur %.1f",
           a->agents[i].cfg.name, a->wins[i], tally_ms_per_move(t),
           tally_work_per_sec(t),
           a->agents[i].cfg.engine == ENGINE_MCTS ? "simulations" : "noeuds",
           tally_depth(t));
    if (a->agents[i].cfg.engine == ENGINE_ALPHABETA)
        printf(" | %llu coupes | %llu hits TT",
               (unsigned long long)t->cutoffs, (unsigned long long)t->tt_hits);
    printf("\n");
}

int benchmark_run(int games, double budget_ms)
{
    Arena *a = malloc(sizeof *a);
    if (!a || !arena_create(a, arena_mcts_config(budget_ms),
                            arena_alphabeta_config(budget_ms), games, 2024)) {
        fprintf(stderr, "Mémoire insuffisante pour le benchmark.\n");
        free(a);
        return 1;
    }
    printf("Benchmark : MCTS contre Alpha-Beta, %d parties, %.0f ms par coup\n",
           a->games_total, budget_ms);

    while (!arena_finished(a)) {
        Move m;
        while (!arena_think(a, 1e9, &m)) { }
        if (!arena_commit(a, m)) continue;

        const GameRecord *r = &a->records[a->games_done - 1];
        printf("  partie %3d/%d : %-9s en %2d demi-coups (Perle = %s)\n",
               a->games_done, a->games_total,
               r->winner < 0 ? "nul" : a->agents[r->winner].cfg.name, r->plies,
               a->agents[r->pearl_agent].cfg.name);
        fflush(stdout);
    }

    double low, high;
    const int    n = a->games_total;
    const double score = (a->wins[0] + 0.5 * a->draws) / n;
    wilson_interval(score, n, &low, &high);
    printf("\nBilan\n");
    print_agent(a, 0);
    print_agent(a, 1);
    printf("  Nuls : %d\n", a->draws);
    printf("  Score MCTS : %.1f %%  (intervalle a 95 %% : %.1f - %.1f %%)\n",
           100 * score, 100 * low, 100 * high);

    const bool saved = arena_write_csv(a, ARENA_CSV_FILE);
    if (saved) printf("  Résultats exportés dans %s\n", ARENA_CSV_FILE);
    else       fprintf(stderr, "Impossible d'écrire %s\n", ARENA_CSV_FILE);
    arena_destroy(a);
    free(a);
    return saved ? 0 : 1;
}
