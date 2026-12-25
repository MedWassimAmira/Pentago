/* ============================================================================
 * agent.c — Niveaux de difficulté et explication des coups
 * ========================================================================== */
#include <stdio.h>
#include "agent.h"
#include "bitboard.h"
#include "rules.h"

#define MCTS_POOL_NODES 1500000      /* x 24 octets = 36 Mo */
#define TT_LOG2_SIZE    19           /* 524 288 entrées x 24 octets = 12 Mo */

/* Constante d'exploration c : 1,2 est classique quand les feuilles valent 0 ou
 * 1 (parties aléatoires). Le Grand Maître mélange l'heuristique au résultat :
 * ses évaluations, bien moins bruitées, demandent beaucoup moins d'exploration.
 * La valeur 0,25 a été retenue après des tournois contre l'Alpha-Bêta. */
const AgentConfig LEVELS[LEVEL_COUNT] = {
    [LEVEL_NOVICE]     = { .name = "Novice", .engine = ENGINE_RANDOM },
    [LEVEL_TACTIC]     = { .name = "Tactique", .engine = ENGINE_ALPHABETA,
                           .budget_ms = 1000, .max_depth = 2, .multi_pv = 3 },
    [LEVEL_STRATEGIST] = { .name = "Stratège", .engine = ENGINE_MCTS,
                           .budget_ms = 400, .exploration = 1.2f },
    [LEVEL_MASTER]     = { .name = "Grand Maître", .engine = ENGINE_MCTS,
                           .budget_ms = 1500, .exploration = 0.25f,
                           .use_heuristic = true },
};

/* Seul le moteur réellement utilisé réserve de la mémoire. */
bool agent_create(Agent *a, AgentConfig cfg, uint64_t seed)
{
    *a = (Agent){ .cfg = cfg, .rng = seed | 1, .done = true };
    if (cfg.engine == ENGINE_ALPHABETA) return ab_create(&a->ab, TT_LOG2_SIZE, seed);
    if (cfg.engine == ENGINE_MCTS) return mcts_create(&a->mcts, MCTS_POOL_NODES, seed);
    return true;
}

void agent_destroy(Agent *a)
{
    if (a->cfg.engine == ENGINE_ALPHABETA) ab_destroy(&a->ab);
    if (a->cfg.engine == ENGINE_MCTS)      mcts_destroy(&a->mcts);
}

/* Novice : gagne s'il le peut, évite de perdre tout de suite, sinon joue au
 * hasard. Il parcourt les coups dans un ordre aléatoire et garde le premier
 * qui ne laisse pas de victoire immédiate à l'adversaire. */
static Move novice_move(Agent *a, const Board *b)
{
    Move moves[MAX_MOVES], win;
    if (rules_find_win(b, &win)) return win;

    const int n = rules_generate(b, moves, true);
    for (int i = 0; i < n; i++) {
        const int j = i + (int)rng_below(&a->rng, (uint32_t)(n - i));
        const Move m = moves[j];
        moves[j] = moves[i];
        moves[i] = m;

        const Board  after = rules_apply(*b, m);
        const Result r = rules_result(&after);
        if (r == RESULT_DRAW) return m;
        if (r == RESULT_ONGOING && !rules_find_win(&after, NULL)) return m;
    }
    return moves[0];                       /* tous les coups perdent */
}

void agent_begin(Agent *a, const Board *b)
{
    a->done = false;
    switch (a->cfg.engine) {
    case ENGINE_RANDOM:
        a->best  = novice_move(a, b);
        a->stats = (AIStats){ .winrate = 0.5f, .progress = 1.0f };
        a->done  = true;
        break;
    case ENGINE_ALPHABETA:
        ab_begin(&a->ab, b, a->cfg.max_depth, a->cfg.budget_ms, a->cfg.multi_pv);
        break;
    case ENGINE_MCTS:
        mcts_begin(&a->mcts, b, (MctsConfig){
            .budget_ms     = a->cfg.budget_ms,
            .exploration   = a->cfg.exploration,
            .use_heuristic = a->cfg.use_heuristic });
        break;
    }
}

bool agent_step(Agent *a, double slice_ms)
{
    if (a->done) return true;
    if (a->cfg.engine == ENGINE_ALPHABETA) {
        a->done  = ab_step(&a->ab, slice_ms);
        a->best  = ab_best_move(&a->ab);
        a->stats = a->ab.stats;
    } else {
        a->done  = mcts_step(&a->mcts, slice_ms);
        a->best  = mcts_best_move(&a->mcts);
        a->stats = a->mcts.stats;
    }
    return a->done;
}

/* ---------------------------------------------------------------------------
 * Explication d'un coup
 * ------------------------------------------------------------------------- */

/* Plus longue ligne ouverte (sans bille adverse) passant par `cell`. */
static int best_open_line(uint64_t own, uint64_t opp, uint64_t cell, int *step)
{
    int best = 0;
    for (int i = 0; i < LINE_COUNT; i++) {
        if (!(LINES[i] & cell) || (LINES[i] & opp)) continue;
        const int count = popcount64(own & LINES[i]);
        if (count > best) { best = count; *step = LINE_STEP[i]; }
    }
    return best;
}

static const char *direction_name(int step)
{
    return step == 1 ? "en ligne" : step == 6 ? "en colonne" : "en diagonale";
}

void agent_explain(const Board *b, Move m, char *buf, size_t size)
{
    const Board after = rules_apply(*b, m);
    const Player me = b->side;
    const Result r = rules_result(&after);

    if (r != RESULT_ONGOING && r != RESULT_DRAW) {
        snprintf(buf, size, m.skip_rot ? "Cinq billes alignées dès la pose !"
                                       : "La rotation complète l'alignement de cinq !");
        return;
    }

    /* Que se passerait-il si on passait son tour ? */
    Board pass = *b;
    pass.side = opponent(me);
    const bool threatened = rules_find_win(&pass, NULL);
    const bool safe = !rules_find_win(&after, NULL);

    /* Que menace-t-on de faire au tour suivant ? */
    Board next = after;
    next.side = me;
    const bool threatens = rules_find_win(&next, NULL);

    const int landing = m.skip_rot ? m.cell : bitboard_rotate_cell(m.cell, m.quad, m.dir);
    int step = 1;
    const int line = best_open_line(after.stones[me], after.stones[opponent(me)],
                                    BIT(landing), &step);
    char first[64];
    if (line >= 2)
        snprintf(first, sizeof first, "Aligne %d billes %s", line, direction_name(step));
    else if (QUAD_CENTERS & BIT(m.cell))
        snprintf(first, sizeof first, "Prend le centre de Q%d, insensible aux rotations",
                 cell_quadrant(m.cell));
    else
        snprintf(first, sizeof first, "Développe Q%d", cell_quadrant(m.cell));

    const char *second = !safe               ? ", mais la position reste critique"
                       : threatened          ? " et pare la menace adverse"
                       : threatens           ? " et menace de gagner au prochain tour"
                                             : "";
    snprintf(buf, size, "%s%s.", first, second);
}
