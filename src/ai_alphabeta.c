/* ============================================================================
 * ai_alphabeta.c — Negamax + Alpha-Bêta
 * ----------------------------------------------------------------------------
 * Negamax   : un seul code pour les deux joueurs, car max(a,b) = -min(-a,-b).
 * Alpha-Bêta: on abandonne une branche dès qu'elle ne peut plus influencer le
 *             choix final (alpha >= beta).
 * Itératif  : chaque profondeur trie les coups de la suivante, ce qui rend
 *             les coupes beaucoup plus fréquentes.
 * ========================================================================== */
#include <math.h>
#include "ai_alphabeta.h"
#include "bitboard.h"
#include "rules.h"
#include "timing.h"

/* ---------------------------------------------------------------------------
 * Heuristique
 * ------------------------------------------------------------------------- */

/* Valeur d'une ligne ouverte (sans bille adverse) selon son remplissage.
 * Une ligne de 4 est une menace critique, d'où la progression rapide. */
static const int LINE_VALUE[6] = { 0, 1, 6, 30, 120, 0 };

/* Les centres ne bougent jamais : une bille y garde sa valeur. */
#define CENTER_BONUS 8

int evaluate_board(const Board *b)
{
    const uint64_t own = b->stones[b->side];
    const uint64_t opp = b->stones[opponent(b->side)];
    int score = CENTER_BONUS * (popcount64(own & QUAD_CENTERS)
                              - popcount64(opp & QUAD_CENTERS));

    for (int i = 0; i < LINE_COUNT; i++) {
        const uint64_t mine = own & LINES[i], theirs = opp & LINES[i];
        if      (!theirs) score += LINE_VALUE[popcount64(mine)];
        else if (!mine)   score -= LINE_VALUE[popcount64(theirs)];
        /* Ligne contenant les deux couleurs : morte, elle ne vaut rien. */
    }
    return score;
}

float score_to_winrate(int score)
{
    if (score >=  SCORE_MATE) return 1.0f;
    if (score <= -SCORE_MATE) return 0.0f;
    return 1.0f / (1.0f + expf(-(float)score / 150.0f));
}

/* ---------------------------------------------------------------------------
 * Tri des coups
 * ------------------------------------------------------------------------- */

/* Note chaque coup avec l'heuristique ; celui de la table passe en tête. */
static void score_moves(const Board *b, const Move *moves, int *scores, int n,
                        const TTEntry *hint)
{
    for (int i = 0; i < n; i++) {
        const Board child = rules_apply(*b, moves[i]);
        scores[i] = -evaluate_board(&child);
        if (hint && moves[i].cell == hint->move.cell
                 && moves[i].quad == hint->move.quad
                 && moves[i].dir  == hint->move.dir) scores[i] = SCORE_INF;
    }
}

/* Amène en position i le meilleur coup restant (tri par sélection paresseux :
 * inutile de trier la fin de la liste si une coupe survient avant). */
static void pick_best(Move *moves, int *scores, int n, int i)
{
    int best = i;
    for (int j = i + 1; j < n; j++)
        if (scores[j] > scores[best]) best = j;

    const Move m = moves[i];  moves[i]  = moves[best];  moves[best]  = m;
    const int  s = scores[i]; scores[i] = scores[best]; scores[best] = s;
}

/* ---------------------------------------------------------------------------
 * Negamax
 * ------------------------------------------------------------------------- */

/* Les scores de victoire dépendent de la distance à la racine : on les
 * convertit en distance au nœud courant avant de les mémoriser. */
static int score_to_tt(int s, int ply)
{
    return s >= SCORE_MATE ? s + ply : s <= -SCORE_MATE ? s - ply : s;
}
static int score_from_tt(int s, int ply)
{
    return s >= SCORE_MATE ? s - ply : s <= -SCORE_MATE ? s + ply : s;
}

/* L'horloge n'est lue qu'un nœud sur 256 : elle coûte plus cher qu'un nœud. */
static bool must_pause(AlphaBeta *ab)
{
    if ((ab->stats.nodes & 255) == 0 && time_now_ms() >= ab->slice_end)
        ab->paused = true;
    return ab->paused;
}

/* Cas où l'on connaît la valeur d'un nœud sans explorer ses enfants. */
static bool leaf_value(AlphaBeta *ab, const Board *b, int depth,
                       int alpha, int beta, int ply, int *value)
{
    /* 1) Partie terminée ? */
    const Result r = rules_result(b);
    if (r == RESULT_DRAW) { *value = 0; return true; }
    if (r != RESULT_ONGOING) {
        const Player winner = (r == RESULT_PEARL) ? PEARL : OBSIDIAN;
        *value = winner == b->side ? SCORE_WIN - ply : -(SCORE_WIN - ply);
        return true;
    }
    /* 2) Victoire en un coup : inutile de chercher plus loin. */
    if (rules_find_win(b, NULL)) { *value = SCORE_WIN - (ply + 1); return true; }
    if (depth == 0)              { *value = evaluate_board(b);     return true; }

    /* 3) Position déjà analysée assez profondément ? */
    const TTEntry *hit = tt_probe(&ab->tt, zobrist_hash(b));
    if (!hit || hit->depth < depth) return false;
    *value = score_from_tt(hit->score, ply);
    const bool usable = hit->flag == TT_EXACT
                     || (hit->flag == TT_LOWER && *value >= beta)
                     || (hit->flag == TT_UPPER && *value <= alpha);
    ab->stats.tt_hits += usable;
    return usable;
}

/* Prépare un étage : coups légaux, triés seulement si le sous-arbre est assez
 * grand pour rentabiliser le tri. */
static void open_frame(AlphaBeta *ab, AbFrame *f, const Board *b,
                       int depth, int alpha)
{
    f->count  = rules_generate(b, f->moves, true);
    f->index  = 0;
    f->alpha  = f->alpha0 = alpha;
    f->best   = -SCORE_INF;
    f->active = true;
    if (depth >= 2) {
        score_moves(b, f->moves, f->order, f->count, tt_probe(&ab->tt, zobrist_hash(b)));
    } else {
        for (int i = 0; i < f->count; i++) f->order[i] = 0;
    }
}

/* Valeur de la position pour le joueur au trait, dans la fenêtre [alpha, beta].
 * Si ab->paused devient vrai, la valeur renvoyée est à ignorer : il suffit de
 * rappeler la fonction avec les mêmes arguments pour reprendre le calcul. */
static int negamax(AlphaBeta *ab, const Board *b, int depth,
                   int alpha, int beta, int ply)
{
    AbFrame *f = &ab->frames[ply];
    if (!f->active) {
        int value;
        ab->stats.nodes++;
        if (must_pause(ab)) return 0;
        if (leaf_value(ab, b, depth, alpha, beta, ply, &value)) return value;
        open_frame(ab, f, b, depth, alpha);
    }

    for (; f->index < f->count; f->index++) {
        if (depth >= 2) pick_best(f->moves, f->order, f->count, f->index);
        const Move  m     = f->moves[f->index];
        const Board child = rules_apply(*b, m);
        const int   score = -negamax(ab, &child, depth - 1, -beta, -f->alpha, ply + 1);
        if (ab->paused) return 0;                 /* l'étage reste actif */

        if (score > f->best)  { f->best = score; f->best_move = m; }
        if (score > f->alpha) f->alpha = score;
        if (f->alpha >= beta) { ab->stats.cutoffs++; break; }      /* coupe ! */
    }
    f->active = false;

    /* Mémorisation : minorant (après coupe), score exact ou majorant. */
    const TTFlag flag = f->best >= beta      ? TT_LOWER
                      : f->best > f->alpha0  ? TT_EXACT : TT_UPPER;
    tt_store(&ab->tt, zobrist_hash(b), depth, score_to_tt(f->best, ply),
             flag, f->best_move);
    return f->best;
}

/* ---------------------------------------------------------------------------
 * Racine : approfondissement itératif découpé en tranches
 * ------------------------------------------------------------------------- */
bool ab_create(AlphaBeta *ab, int tt_log2_size, uint64_t seed)
{
    *ab = (AlphaBeta){ .rng = seed | 1, .done = true };
    return tt_create(&ab->tt, tt_log2_size);
}

void ab_destroy(AlphaBeta *ab) { tt_destroy(&ab->tt); }

void ab_begin(AlphaBeta *ab, const Board *root, int max_depth,
              double budget_ms, int multi_pv)
{
    ab->root      = *root;
    ab->max_depth = max_depth;
    ab->budget_ms = budget_ms;
    ab->multi_pv  = multi_pv;
    ab->spent_ms  = 0;
    ab->depth     = 1;
    ab->index     = 0;
    for (int i = 0; i < AB_MAX_PLY; i++) ab->frames[i].active = false;
    ab->stats     = (AIStats){ .winrate = 0.5f };
    ab->count     = rules_generate(root, ab->moves, true);
    ab->done      = ab->count == 0;

    /* Mélange : à scores égaux, l'IA varie ses coups d'une partie à l'autre. */
    for (int i = ab->count - 1; i > 0; i--) {
        const int  j = (int)rng_below(&ab->rng, (uint32_t)i + 1);
        const Move m = ab->moves[i];
        ab->moves[i] = ab->moves[j];
        ab->moves[j] = m;
    }
    score_moves(root, ab->moves, ab->scores, ab->count, NULL);
    for (int i = 0; i < ab->count; i++)
        pick_best(ab->moves, ab->scores, ab->count, i);

    /* Une victoire en un coup rend toute recherche superflue. */
    Move win;
    if (rules_find_win(root, &win)) {
        ab->moves[0]  = win;
        ab->scores[0] = SCORE_WIN - 1;
        ab->done      = true;
        ab->stats.depth   = 1;
        ab->stats.winrate = 1.0f;
        ab->stats.progress = 1.0f;
        ab->stats.top_count = 1;
        ab->stats.top_move[0] = win;
        ab->stats.top_winrate[0] = 1.0f;
    }
}

/* Borne alpha de la racine : le multi_pv-ième meilleur score déjà connu. Les
 * coups moins bons sont élagués, les meilleurs reçoivent un score exact. */
static int root_alpha(const AlphaBeta *ab)
{
    int top[TOP_MOVES] = { -SCORE_INF, -SCORE_INF, -SCORE_INF };
    for (int i = 0; i < ab->index; i++) {
        int s = ab->scores[i];
        for (int k = 0; k < ab->multi_pv; k++) {
            if (s > top[k]) { const int t = top[k]; top[k] = s; s = t; }
        }
    }
    return top[ab->multi_pv - 1];
}

/* Clôt une itération : trie les coups et décide s'il faut aller plus loin. */
static void finish_iteration(AlphaBeta *ab)
{
    for (int i = 0; i < ab->count; i++)
        pick_best(ab->moves, ab->scores, ab->count, i);

    const int best  = ab->scores[0];
    const int empty = CELL_COUNT
                    - popcount64(ab->root.stones[0] | ab->root.stones[1]);
    ab->stats.depth = ab->depth;
    if (best >= SCORE_MATE || best <= -SCORE_MATE      /* issue forcée    */
        || ab->depth >= ab->max_depth || ab->depth >= empty)
        ab->done = true;
    else { ab->depth++; ab->index = 0; }
}

/* Budget épuisé en pleine itération : on garde le meilleur coup déjà confirmé à cette
 * profondeur. Le favori précédent est analysé en premier, donc le résultat
 * n'est jamais pire que celui de l'itération complète. */
static void finish_interrupted(AlphaBeta *ab)
{
    ab->done = true;
    if (ab->index > 0) pick_best(ab->moves, ab->scores, ab->index, 0);
}

static void update_stats(AlphaBeta *ab)
{
    AIStats *s = &ab->stats;
    s->elapsed_ms    = ab->spent_ms;
    s->nodes_per_sec = ab->spent_ms > 0 ? (double)s->nodes * 1000.0 / ab->spent_ms : 0;
    s->progress      = ab->done ? 1.0f : (float)(ab->spent_ms / ab->budget_ms);

    /* Pendant une itération, seuls les coups déjà analysés sont comparables. */
    if (!ab->done && ab->index < ab->multi_pv) return;
    const int seen = ab->done ? ab->count : ab->index;
    int used[TOP_MOVES];
    s->top_count = 0;
    for (int k = 0; k < ab->multi_pv && k < seen; k++) {
        int best = -1;
        for (int i = 0; i < seen; i++) {
            bool taken = false;
            for (int u = 0; u < k; u++) taken |= (used[u] == i);
            if (!taken && (best < 0 || ab->scores[i] > ab->scores[best])) best = i;
        }
        /* Le coup réellement joué est toujours moves[0] : il reste premier. */
        if (ab->done && k == 0) best = 0;
        used[k] = best;
        s->top_move[k]    = ab->moves[best];
        s->top_winrate[k] = score_to_winrate(ab->scores[best]);
        s->top_count++;
    }
    if (s->top_count) s->winrate = s->top_winrate[0];
}

bool ab_step(AlphaBeta *ab, double slice_ms)
{
    if (ab->done) return true;
    const double start    = time_now_ms();
    const double deadline = start + ab->budget_ms - ab->spent_ms;
    ab->slice_end = fmin(start + slice_ms, deadline);
    ab->paused    = false;

    while (!ab->done) {
        const Board child = rules_apply(ab->root, ab->moves[ab->index]);
        const int score = -negamax(ab, &child, ab->depth - 1,
                                   -SCORE_INF, -root_alpha(ab), 1);
        if (ab->paused) break;
        ab->scores[ab->index++] = score;
        if (ab->index == ab->count) finish_iteration(ab);
    }
    if (!ab->done && time_now_ms() >= deadline) finish_interrupted(ab);

    ab->spent_ms += time_now_ms() - start;
    update_stats(ab);
    return ab->done;
}

Move ab_best_move(const AlphaBeta *ab) { return ab->moves[0]; }
