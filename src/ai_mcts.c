/* ============================================================================
 * ai_mcts.c — MCTS + UCB1 + playouts intelligents + issues prouvées
 * ----------------------------------------------------------------------------
 * Une itération = Sélection -> Expansion -> Simulation -> Rétropropagation.
 *
 * Convention de perspective (source d'erreur classique !) : node->wins compte
 * les gains du joueur qui VIENT de jouer pour arriver au nœud. Un parent
 * choisit donc simplement l'enfant au meilleur ratio wins/visits, et la
 * valeur s'inverse (v -> 1 - v) à chaque étage remonté.
 * ========================================================================== */
#include <math.h>
#include <stdlib.h>
#include "ai_alphabeta.h"      /* evaluate_board() pour le tri heuristique */
#include "ai_mcts.h"
#include "bitboard.h"
#include "rules.h"
#include "timing.h"
#include "zobrist.h"

#define EXPAND_VISITS  3       /* visites avant de développer une feuille   */
#define HEURISTIC_MIX  0.5f    /* poids de l'heuristique dans une feuille   */
#define MAX_DEPTH      (CELL_COUNT + 2)
#define BATCH          16      /* itérations entre deux lectures d'horloge  */

/* ---------------------------------------------------------------------------
 * Arène de nœuds
 * ------------------------------------------------------------------------- */
bool mcts_create(Mcts *m, int32_t capacity, uint64_t seed)
{
    *m = (Mcts){ .capacity = capacity, .rng = seed | 1, .done = true };
    m->pool = malloc((size_t)capacity * sizeof *m->pool);
    return m->pool != NULL;
}

void mcts_destroy(Mcts *m)
{
    free(m->pool);
    m->pool = NULL;
}

/* ---------------------------------------------------------------------------
 * Phase 1 — Sélection (UCB1)
 * ------------------------------------------------------------------------- */

/* UCB1 = w/n + c * sqrt(ln N / n) : exploitation + exploration. */
static float ucb1(const MctsNode *child, float log_parent, float c, float bias)
{
    const float n = (float)child->visits;
    return child->wins / n + c * sqrtf(log_parent / n)
         + bias * child->prior / (n + 1.0f);
}

/* Renvoie l'enfant à explorer, ou -1 s'il n'en reste aucun d'intéressant. */
static int32_t select_child(const Mcts *m, const MctsNode *node)
{
    const float log_n = logf((float)node->visits + 1.0f);
    const float bias  = m->cfg.use_heuristic ? 0.5f : 0.0f;

    /* Élargissement progressif : on ne considère d'abord que les meilleurs
     * coups selon l'heuristique, puis de plus en plus avec les visites. */
    int width = node->child_count;
    if (m->cfg.use_heuristic)
        width = 6 + (int)(2.0f * sqrtf((float)node->visits));

    int32_t best = -1;
    float best_score = -1.0f;
    for (int32_t i = node->first_child;
         i < node->first_child + node->child_count && width > 0; i++) {
        const MctsNode *child = &m->pool[i];
        if (child->proof == PROOF_LOSS) continue;   /* perdant : jamais joué */
        width--;
        if (child->visits == 0) return i;           /* UCB1 infini          */
        const float score = ucb1(child, log_n, m->cfg.exploration, bias);
        if (score > best_score) { best_score = score; best = i; }
    }
    return best;
}

/* ---------------------------------------------------------------------------
 * Phase 2 — Expansion
 * ------------------------------------------------------------------------- */
static int by_prior_desc(const void *a, const void *b)
{
    const float pa = ((const MctsNode *)a)->prior, pb = ((const MctsNode *)b)->prior;
    return (pa < pb) - (pa > pb);
}

/* Crée d'un bloc tous les enfants distincts. Si l'arène est pleine, le nœud
 * reste une feuille : la recherche continue sans allouer ni planter. */
static void expand(Mcts *m, int32_t index, const Board *b)
{
    Move moves[MAX_MOVES];
    const int n = rules_generate(b, moves, true);
    if (m->used + n > m->capacity) return;

    MctsNode *children = &m->pool[m->used];
    for (int i = 0; i < n; i++) {
        children[i] = (MctsNode){ .move = moves[i], .prior = 0.5f };
        if (m->cfg.use_heuristic) {
            const Board after = rules_apply(*b, moves[i]);
            children[i].prior = score_to_winrate(-evaluate_board(&after));
        }
    }
    if (m->cfg.use_heuristic) {
        qsort(children, (size_t)n, sizeof *children, by_prior_desc);
    } else {
        for (int i = n - 1; i > 0; i--) {           /* ordre aléatoire */
            const int j = (int)rng_below(&m->rng, (uint32_t)i + 1);
            const MctsNode t = children[i];
            children[i] = children[j];
            children[j] = t;
        }
    }
    m->pool[index].first_child = m->used;
    m->pool[index].child_count = (uint16_t)n;
    m->used += n;
}

/* ---------------------------------------------------------------------------
 * Phase 3 — Simulation (« heavy playout »)
 * ------------------------------------------------------------------------- */

/* Choisit au hasard une case parmi les bits à 1. */
static int random_cell(uint64_t cells, uint64_t *rng)
{
    uint32_t skip = rng_below(rng, (uint32_t)popcount64(cells));
    while (skip--) cells &= cells - 1;
    return lowest_bit(cells);
}

/* Termine la partie au hasard, SAUF si une victoire immédiate existe : elle
 * est alors jouée. Renvoie le gain du joueur qui vient de jouer. */
static float playout(Board b, uint64_t *rng)
{
    const Player just_moved = opponent(b.side);
    for (;;) {
        if (rules_find_win(&b, NULL)) return b.side == just_moved ? 1.0f : 0.0f;

        const uint64_t empty = ~(b.stones[0] | b.stones[1]) & FULL_BOARD;
        const uint32_t rot = rng_below(rng, ROT_COUNT);
        const Move m = { .cell = (uint8_t)random_cell(empty, rng),
                         .quad = (uint8_t)(rot >> 1), .dir = (uint8_t)(rot & 1) };
        b = rules_apply(b, m);

        const Result r = rules_result(&b);
        if (r == RESULT_ONGOING) continue;
        if (r == RESULT_DRAW)    return 0.5f;
        return ((r == RESULT_PEARL) == (just_moved == PEARL)) ? 1.0f : 0.0f;
    }
}

/* Simulation du Grand Maître : le résultat d'une seule partie aléatoire est
 * très bruité, on le mélange donc à l'avis (stable) de l'heuristique. */
static float informed_playout(Board b, uint64_t *rng)
{
    const float opinion = 1.0f - score_to_winrate(evaluate_board(&b));
    return HEURISTIC_MIX * opinion + (1.0f - HEURISTIC_MIX) * playout(b, rng);
}

/* ---------------------------------------------------------------------------
 * Issues prouvées (« MCTS-Solver »)
 * ------------------------------------------------------------------------- */

/* Première visite d'un nœud : la partie est-elle finie, ou l'adversaire
 * gagne-t-il au coup suivant ? Dans ce cas la simulation est inutile. */
static Proof immediate_proof(const Board *b)
{
    const Result r = rules_result(b);
    if (r == RESULT_DRAW) return PROOF_DRAW;
    if (r != RESULT_ONGOING)
        return ((r == RESULT_PEARL) == (b->side == OBSIDIAN)) ? PROOF_WIN : PROOF_LOSS;
    return rules_find_win(b, NULL) ? PROOF_LOSS : PROOF_NONE;
}

/* Un enfant gagnant -> nœud perdant. Tous les enfants perdants -> gagnant. */
static Proof proof_from_children(const Mcts *m, const MctsNode *node)
{
    bool any_draw = false, any_open = false;
    for (int i = 0; i < node->child_count; i++) {
        const uint8_t p = m->pool[node->first_child + i].proof;
        if (p == PROOF_WIN) return PROOF_LOSS;
        any_open |= (p == PROOF_NONE);
        any_draw |= (p == PROOF_DRAW);
    }
    if (any_open) return PROOF_NONE;
    return any_draw ? PROOF_DRAW : PROOF_WIN;
}

static float proof_value(uint8_t proof)
{
    return proof == PROOF_WIN ? 1.0f : proof == PROOF_LOSS ? 0.0f : 0.5f;
}

/* ---------------------------------------------------------------------------
 * Phase 4 — Rétropropagation
 * ------------------------------------------------------------------------- */
static void backpropagate(Mcts *m, const int32_t *path, int depth, float value)
{
    for (int i = depth; i >= 0; i--) {
        MctsNode *node = &m->pool[path[i]];
        node->visits++;
        node->wins += value;
        value = 1.0f - value;              /* changement de joueur */
    }
}

/* Remonte une preuve tant qu'elle suffit à conclure sur le parent. */
static void propagate_proof(Mcts *m, const int32_t *path, int depth)
{
    for (int i = depth - 1; i >= 0; i--) {
        MctsNode *parent = &m->pool[path[i]];
        parent->proof = (uint8_t)proof_from_children(m, parent);
        if (parent->proof == PROOF_NONE) return;
    }
}

/* ---------------------------------------------------------------------------
 * Une itération complète
 * ------------------------------------------------------------------------- */
static void iterate(Mcts *m)
{
    int32_t path[MAX_DEPTH] = { 0 };       /* du nœud racine à la feuille */
    int     depth = 0;
    Board   b = m->root;

    for (;;) {
        MctsNode *node = &m->pool[path[depth]];
        if (node->proof != PROOF_NONE) break;
        if (node->child_count == 0) {
            if (depth > 0 && node->visits < EXPAND_VISITS) break;
            expand(m, path[depth], &b);
            if (node->child_count == 0) break;             /* arène pleine */
        }

        const int32_t chosen = select_child(m, node);
        if (chosen < 0) break;
        const Board next = rules_apply(b, m->pool[chosen].move);
        path[depth + 1]  = chosen;

        MctsNode *child = &m->pool[chosen];
        if (child->visits == 0) {
            child->proof = (uint8_t)immediate_proof(&next);
            if (child->proof != PROOF_NONE) propagate_proof(m, path, depth + 1);
            /* Coup suicidaire : on l'écarte et on en choisit un autre, sans
             * fausser les statistiques du parent. */
            if (child->proof == PROOF_LOSS) continue;
        }
        b = next;
        depth++;
    }

    const MctsNode *leaf = &m->pool[path[depth]];
    float value;
    if (leaf->proof != PROOF_NONE) value = proof_value(leaf->proof);
    else if (m->cfg.use_heuristic) value = informed_playout(b, &m->rng);
    else                           value = playout(b, &m->rng);
    backpropagate(m, path, depth, value);
    if (depth > m->stats.depth) m->stats.depth = depth;
    m->stats.iterations++;
}

/* ---------------------------------------------------------------------------
 * Pilotage de la recherche
 * ------------------------------------------------------------------------- */

/* Associe chaque coup brut (case x rotation) à l'enfant qui atteint la même
 * position : la carte de chaleur est complète malgré la déduplication. */
static void map_raw_moves(Mcts *m)
{
    uint64_t hashes[MAX_MOVES];
    const MctsNode *root = &m->pool[0];
    const uint64_t taken = m->root.stones[0] | m->root.stones[1];

    for (int i = 0; i < root->child_count; i++) {
        const Board after = rules_apply(m->root, m->pool[root->first_child + i].move);
        hashes[i] = zobrist_hash(&after);
    }
    for (int cell = 0; cell < CELL_COUNT; cell++) {
        const bool wins = has_five(m->root.stones[m->root.side] | BIT(cell));
        for (int rot = 0; rot < ROT_COUNT; rot++) {
            m->raw_child[cell][rot] = -1;
            if (taken & BIT(cell)) continue;
            const Move mv = { (uint8_t)cell, (uint8_t)(rot >> 1), (uint8_t)(rot & 1), wins };
            const Board after = rules_apply(m->root, mv);
            const uint64_t h = zobrist_hash(&after);
            for (int i = 0; i < root->child_count; i++)
                if (hashes[i] == h) { m->raw_child[cell][rot] = root->first_child + i; break; }
        }
    }
}

void mcts_begin(Mcts *m, const Board *root, MctsConfig cfg)
{
    m->cfg      = cfg;
    m->root     = *root;
    m->used     = 1;                       /* vider l'arène = une affectation */
    m->pool[0]  = (MctsNode){ 0 };
    m->spent_ms = 0;
    m->done     = false;
    m->stats    = (AIStats){ .winrate = 0.5f };
    expand(m, 0, root);
    map_raw_moves(m);

    /* Une victoire en un coup est prouvée d'emblée. */
    for (int i = 1; i < m->used; i++) {
        const Board after = rules_apply(*root, m->pool[i].move);
        if (immediate_proof(&after) == PROOF_WIN) {
            m->pool[i].proof  = PROOF_WIN;
            m->pool[i].visits = 1;
            m->pool[i].wins   = 1.0f;
            m->pool[0].proof  = PROOF_LOSS;
        }
    }
}

/* Taux de victoire d'un enfant, preuve comprise. */
static float child_winrate(const MctsNode *n)
{
    if (n->proof != PROOF_NONE) return proof_value(n->proof);
    return n->visits ? n->wins / (float)n->visits : 0.0f;
}

/* « Enfant robuste » : le plus visité, sauf issue prouvée. */
static double child_rank(const MctsNode *n)
{
    if (n->proof == PROOF_WIN)  return 1e12;
    if (n->proof == PROOF_LOSS) return -1e12 + n->visits;
    return n->visits;
}

static void update_stats(Mcts *m)
{
    AIStats *s = &m->stats;
    const MctsNode *root = &m->pool[0];
    s->nodes         = (uint64_t)m->used;
    s->elapsed_ms    = m->spent_ms;
    s->nodes_per_sec = m->spent_ms > 0 ? (double)s->iterations * 1000.0 / m->spent_ms : 0;
    s->progress      = m->done ? 1.0f : (float)(m->spent_ms / m->cfg.budget_ms);

    /* Trois meilleurs coups : insertion dans un petit podium. */
    double rank[TOP_MOVES];
    s->top_count = 0;
    for (int i = 0; i < root->child_count; i++) {
        const MctsNode *c = &m->pool[root->first_child + i];
        const double r = child_rank(c);
        int k = s->top_count;
        while (k > 0 && r > rank[k - 1]) k--;
        if (k >= TOP_MOVES) continue;
        if (s->top_count < TOP_MOVES) s->top_count++;
        for (int j = s->top_count - 1; j > k; j--) {
            rank[j]           = rank[j - 1];
            s->top_move[j]    = s->top_move[j - 1];
            s->top_winrate[j] = s->top_winrate[j - 1];
        }
        rank[k]           = r;
        s->top_move[k]    = c->move;
        s->top_winrate[k] = child_winrate(c);
    }
    if (s->top_count) s->winrate = s->top_winrate[0];
}

bool mcts_step(Mcts *m, double slice_ms)
{
    const double start = time_now_ms();
    double now = start;

    while (!m->done) {
        if (m->pool[0].proof != PROOF_NONE
            || m->spent_ms + (now - start) >= m->cfg.budget_ms
            || (m->cfg.max_iterations && m->stats.iterations >= m->cfg.max_iterations)) {
            m->done = true;
            break;
        }
        if (now - start >= slice_ms) break;
        for (int i = 0; i < BATCH && m->pool[0].proof == PROOF_NONE; i++) iterate(m);
        now = time_now_ms();
    }
    m->spent_ms += now - start;
    update_stats(m);
    return m->done;
}

Move mcts_best_move(const Mcts *m) { return m->stats.top_move[0]; }

void mcts_extend(Mcts *m, double new_budget_ms)
{
    m->cfg.budget_ms = new_budget_ms;
    if (m->pool[0].proof == PROOF_NONE && m->spent_ms < new_budget_ms) m->done = false;
}

float mcts_move_winrate(const Mcts *m, Move move)
{
    const int32_t i = m->raw_child[move.cell][move.quad * 2 + move.dir];
    if (i < 0) return -1.0f;
    const MctsNode *c = &m->pool[i];
    return (c->visits == 0 && c->proof == PROOF_NONE) ? -1.0f : child_winrate(c);
}

void mcts_heatmap(const Mcts *m, Heatmap *out)
{
    for (int cell = 0; cell < CELL_COUNT; cell++) {
        const bool wins = has_five(m->root.stones[m->root.side] | BIT(cell));
        double best_rank = -1e18;
        out->winrate[cell]   = -1.0f;
        out->best_move[cell] = (Move){ .cell = (uint8_t)cell };
        for (int rot = 0; rot < ROT_COUNT; rot++) {
            const int32_t idx = m->raw_child[cell][rot];
            if (idx < 0) continue;
            const MctsNode *c = &m->pool[idx];
            if (c->visits == 0 && c->proof == PROOF_NONE) continue;
            if (child_rank(c) <= best_rank) continue;
            best_rank = child_rank(c);
            out->winrate[cell]   = child_winrate(c);
            out->best_move[cell] = (Move){ (uint8_t)cell, (uint8_t)(rot >> 1),
                                           (uint8_t)(rot & 1), wins };
        }
    }
}
