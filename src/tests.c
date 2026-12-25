/* ============================================================================
 * tests.c — Suite de tests unitaires
 * ----------------------------------------------------------------------------
 * Principe : chaque routine optimisée est comparée à une version naïve, lente
 * mais évidente, sur des milliers de positions tirées au hasard.
 * ========================================================================== */
#include <stdio.h>
#include "agent.h"
#include "bitboard.h"
#include "puzzles.h"
#include "rules.h"
#include "tests.h"

static int g_checks, g_failures;

static void check(bool ok, const char *what)
{
    g_checks++;
    if (ok) return;
    g_failures++;
    printf("    ECHEC : %s\n", what);
}

/* ---------------------------------------------------------------------------
 * Outils : versions naïves et positions aléatoires
 * ------------------------------------------------------------------------- */

/* Cherche 5 billes consécutives avec des boucles, sans aucune astuce. */
static bool naive_has_five(uint64_t b)
{
    static const int DR[4] = { 0, 1, 1, 1 }, DC[4] = { 1, 0, 1, -1 };
    for (int r = 0; r < 6; r++)
        for (int c = 0; c < 6; c++)
            for (int d = 0; d < 4; d++) {
                int k = 0;
                while (k < 5) {
                    const int rr = r + k * DR[d], cc = c + k * DC[d];
                    if (rr < 0 || rr > 5 || cc < 0 || cc > 5) break;
                    if (!(b & BIT(rr * 6 + cc))) break;
                    k++;
                }
                if (k == 5) return true;
            }
    return false;
}

/* Position atteinte après `plies` coups aléatoires (partie non terminée). */
static Board random_position(int plies, uint64_t *rng)
{
    for (;;) {
        Board b = board_empty();
        int i = 0;
        for (; i < plies; i++) {
            Move moves[MAX_MOVES];
            const int n = rules_generate(&b, moves, false);
            b = rules_apply(b, moves[rng_below(rng, (uint32_t)n)]);
            if (rules_result(&b) != RESULT_ONGOING) break;
        }
        if (i == plies) return b;
    }
}

static bool same_board(const Board *a, const Board *b)
{
    return a->stones[0] == b->stones[0] && a->stones[1] == b->stones[1]
        && a->side == b->side;
}

/* ---------------------------------------------------------------------------
 * Tests
 * ------------------------------------------------------------------------- */
static void test_rotations(void)
{
    for (int q = 0; q < QUAD_COUNT; q++) {
        for (unsigned p = 0; p < 512; p++) {
            const uint64_t b = quad_deposit(p, q);
            uint64_t cw = b, ccw = b;
            for (int i = 0; i < 4; i++) {
                cw  = quad_rotate(cw, q, ROT_CW);
                ccw = quad_rotate(ccw, q, ROT_CCW);
            }
            check(cw == b && ccw == b, "4 rotations = identité");
            check(quad_rotate(quad_rotate(b, q, ROT_CW), q, ROT_CCW) == b,
                  "horaire puis antihoraire = identité");
            check(quad_extract(b, q) == p, "extraction inverse de l'insertion");
        }
    }
    check(bitboard_rotate_cell(0, 0, ROT_CW) == 2,   "A1 va en C1 (horaire)");
    check(bitboard_rotate_cell(0, 0, ROT_CCW) == 12, "A1 va en A3 (antihoraire)");
    check(bitboard_rotate_cell(7, 0, ROT_CW) == 7,   "le centre de Q0 est fixe");
    check(quad_rotate(BIT(35), 0, ROT_CW) == BIT(35), "les autres quadrants sont intacts");
}

static void test_alignments(void)
{
    uint64_t rng = 12345;
    int per_step[8] = { 0 };

    for (int i = 0; i < LINE_COUNT; i++) {
        per_step[LINE_STEP[i]]++;
        check(popcount64(LINES[i]) == 5, "une ligne contient 5 cases");
        check(has_five(LINES[i]), "chacune des 32 lignes est détectée");
        for (uint64_t c = LINES[i]; c; c &= c - 1) {
            const uint64_t four = LINES[i] & ~BIT(lowest_bit(c));
            check(!has_five(four), "4 billes ne suffisent pas");
            check(bitboard_winning_cells(four) & BIT(lowest_bit(c)),
                  "la case manquante est trouvée");
        }
    }
    check(per_step[1] == 12 && per_step[6] == 12 && per_step[7] == 4 && per_step[5] == 4,
          "12 horizontales, 12 verticales, 4 + 4 diagonales");

    /* Débordements de bord : E1 D1... jusqu'à la ligne suivante, etc. */
    check(!has_five(BIT(2) | BIT(3) | BIT(4) | BIT(5) | BIT(6)), "pas de débordement");

    for (int i = 0; i < 200000; i++) {      /* plateaux denses au hasard */
        const uint64_t b = (rng_next(&rng) | rng_next(&rng)) & FULL_BOARD;
        if (has_five(b) != naive_has_five(b)) { check(false, "has_five = naïf"); break; }
    }
    check(true, "comparaison naïve");
}

static void test_rules(void)
{
    /* Victoire immédiate : la rotation est omise, et doit l'être. */
    Board b = board_empty();
    b.stones[PEARL]    = BIT(0) | BIT(1) | BIT(2) | BIT(3);
    b.stones[OBSIDIAN] = BIT(30) | BIT(32) | BIT(34) | BIT(20);
    const Move win  = { .cell = 4, .skip_rot = 1 };
    const Move spin = { .cell = 4, .quad = 0, .dir = ROT_CW };
    check(rules_is_legal(&b, win),   "victoire immédiate acceptée");
    check(!rules_is_legal(&b, spin), "pas de rotation après la victoire");
    Board after = rules_apply(b, win);
    check(rules_result(&after) == RESULT_PEARL, "Perle gagne à la pose");
    check(!rules_is_legal(&b, (Move){ .cell = 0 }), "case occupée refusée");
    check(!rules_is_legal(&b, (Move){ .cell = 5, .skip_rot = 1 }),
          "rotation obligatoire sans alignement");

    /* Double alignement après rotation de Q0 : match nul. */
    b = board_empty();
    b.stones[PEARL]    = BIT(3) | BIT(4) | BIT(0) | BIT(6);
    b.stones[OBSIDIAN] = BIT(9) | BIT(10) | BIT(1) | BIT(7) | BIT(13);
    after = rules_apply(b, (Move){ .cell = 12, .quad = 0, .dir = ROT_CW });
    check(rules_result(&after) == RESULT_DRAW, "double alignement = nul");
    check(!puzzle_is_solved_by(&PUZZLES[3], (Move){ .cell = 8, .quad = 1, .dir = 0 }),
          "un coup quelconque ne résout pas un défi");

    /* Plateau plein sans alignement : damier de blocs 2x2 décalés. */
    static const char *FULL[6] = { "PPOPPO", "OOPOOP", "PPOPPO",
                                   "OOPOOP", "PPOPPO", "OOPOOP" };
    b = board_empty();
    for (int i = 0; i < CELL_COUNT; i++)
        b.stones[FULL[i / 6][i % 6] == 'P' ? PEARL : OBSIDIAN] |= BIT(i);
    check(!naive_has_five(b.stones[0]) && !naive_has_five(b.stones[1]), "position valide");
    check(rules_result(&b) == RESULT_DRAW, "plateau plein = nul");
}

static void test_moves(void)
{
    uint64_t rng = 777;
    Move moves[MAX_MOVES];
    const Board start = board_empty();
    check(rules_generate(&start, moves, false) == 288, "288 coups bruts au départ");
    check(rules_generate(&start, moves, true) == 36,   "36 positions distinctes");

    for (int t = 0; t < 600; t++) {
        const Board b = random_position((int)rng_below(&rng, 26), &rng);
        Move all[MAX_MOVES], unique[MAX_MOVES];
        const int n = rules_generate(&b, all, false);
        const int u = rules_generate(&b, unique, true);
        Board reached[MAX_MOVES];
        bool any_win = false, undo_ok = true;
        int distinct = 0;

        for (int i = 0; i < n; i++) {
            const Board a = rules_apply(b, all[i]);
            const Board back = rules_undo(a, all[i]);
            undo_ok &= same_board(&back, &b) && rules_is_legal(&b, all[i]);
            any_win |= rules_result(&a) == (b.side == PEARL ? RESULT_PEARL : RESULT_OBSIDIAN);
            bool known = false;
            for (int j = 0; j < distinct && !known; j++) known = same_board(&reached[j], &a);
            if (!known) reached[distinct++] = a;
        }
        check(undo_ok, "annuler restaure la position");
        check(u == distinct, "déduplication exacte");

        Move win;
        const bool found = rules_find_win(&b, &win);
        check(found == any_win, "find_win = force brute");
        if (found) {
            const Board a = rules_apply(b, win);
            check(rules_is_legal(&b, win) && rules_result(&a)
                  == (b.side == PEARL ? RESULT_PEARL : RESULT_OBSIDIAN),
                  "le coup trouvé gagne vraiment");
        }
    }
}

static void test_zobrist(void)
{
    uint64_t rng = 99;
    for (int i = 0; i < 500; i++) {
        const Board a = random_position(10, &rng);
        Board b = a;
        check(zobrist_hash(&a) == zobrist_hash(&b), "même position, même empreinte");
        b.side = opponent(b.side);
        check(zobrist_hash(&a) != zobrist_hash(&b), "le trait compte");
        b = a;
        b.stones[PEARL] ^= BIT(rng_below(&rng, 36));
        check(zobrist_hash(&a) != zobrist_hash(&b), "une bille compte");
    }
}

static void test_puzzles(void)
{
    for (int i = 0; i < PUZZLE_COUNT; i++) {
        const Puzzle *p = &PUZZLES[i];
        const Board b = puzzle_board(p);
        const int diff = popcount64(b.stones[PEARL]) - popcount64(b.stones[OBSIDIAN]);
        char text[96];
        snprintf(text, sizeof text, "défi %d : %s", i + 1, p->title);
        check(rules_result(&b) == RESULT_ONGOING, text);
        check(diff == (p->side == PEARL ? 0 : 1), text);
        check(puzzle_is_solved_by(p, p->solution), text);
        check(puzzle_count_solutions(p) == 1, text);
    }

    /* Défi 4 : au moins un coup mène au nul. Défi 5 : tout autre coup perd. */
    Move moves[MAX_MOVES];
    Board b = puzzle_board(&PUZZLES[3]);
    int draws = 0, survivors = 0;
    int n = rules_generate(&b, moves, false);
    for (int i = 0; i < n; i++) {
        const Board a = rules_apply(b, moves[i]);
        draws += rules_result(&a) == RESULT_DRAW;
    }
    check(draws >= 1, "défi 4 : le piège du nul existe");
    b = puzzle_board(&PUZZLES[4]);
    n = rules_generate(&b, moves, false);
    for (int i = 0; i < n; i++) {
        const Board a = rules_apply(b, moves[i]);
        if (puzzle_is_solved_by(&PUZZLES[4], moves[i])) continue;
        survivors += rules_result(&a) != RESULT_PEARL && !rules_find_win(&a, NULL);
    }
    check(survivors == 0, "défi 5 : la double menace est imparable");
}

/* Suspendre puis reprendre l'Alpha-Bêta ne doit rien changer au résultat. */
static void test_resumable_search(void)
{
    static AlphaBeta whole, sliced;
    uint64_t rng = 2025;
    if (!ab_create(&whole, 16, 1) || !ab_create(&sliced, 16, 1)) {
        check(false, "mémoire");
        return;
    }
    for (int t = 0; t < 8; t++) {
        const Board b = random_position(6 + t, &rng);
        tt_clear(&whole.tt);
        tt_clear(&sliced.tt);
        ab_begin(&whole,  &b, 3, 1e9, 1);
        ab_begin(&sliced, &b, 3, 1e9, 1);
        while (!ab_step(&whole, 1e9)) { }
        while (!ab_step(&sliced, 0.05)) { }
        check(whole.scores[0] == sliced.scores[0], "même score");
        check(whole.stats.cutoffs == sliced.stats.cutoffs, "mêmes coupes");
    }
    ab_destroy(&whole);
    ab_destroy(&sliced);
}

/* Les quatre niveaux doivent gagner quand c'est possible, et parer quand ils
 * le peuvent une menace de victoire immédiate. */
static void test_agents(void)
{
    static Agent agent;
    for (int level = 0; level < LEVEL_COUNT; level++) {
        AgentConfig cfg = LEVELS[level];
        if (cfg.budget_ms > 100) cfg.budget_ms = 100;
        if (!agent_create(&agent, cfg, 4242)) { check(false, "mémoire"); return; }

        for (int i = 0; i < PUZZLE_COUNT; i++) {
            const Board b = puzzle_board(&PUZZLES[i]);
            agent_begin(&agent, &b);
            while (!agent_step(&agent, 5)) { }
            check(puzzle_is_solved_by(&PUZZLES[i], agent.best), cfg.name);
        }
        uint64_t rng = 31;
        for (int t = 0; t < 12; t++) {
            const Board b = random_position(14 + t % 6, &rng);
            Move moves[MAX_MOVES];
            const int n = rules_generate(&b, moves, true);
            bool can_defend = false;
            for (int i = 0; i < n && !can_defend; i++) {
                const Board a = rules_apply(b, moves[i]);
                can_defend = rules_result(&a) == RESULT_ONGOING && !rules_find_win(&a, NULL);
            }
            agent_begin(&agent, &b);
            while (!agent_step(&agent, 5)) { }
            check(rules_is_legal(&b, agent.best), "coup légal");
            const Board a = rules_apply(b, agent.best);
            const Result lost = b.side == PEARL ? RESULT_OBSIDIAN : RESULT_PEARL;
            const bool blunder = rules_result(&a) == lost
                || (rules_result(&a) == RESULT_ONGOING && rules_find_win(&a, NULL));
            check(!(can_defend && blunder), "ne laisse pas de victoire évitable");
        }
        agent_destroy(&agent);
    }
}

/* ---------------------------------------------------------------------------
 * Lancement
 * ------------------------------------------------------------------------- */
int tests_run(void)
{
    static const struct { const char *name; void (*run)(void); } SUITE[] = {
        { "Rotations de quadrants",            test_rotations },
        { "Alignements de 5 (32 lignes)",      test_alignments },
        { "Règles et cas limites",             test_rules },
        { "Génération, annulation, victoires", test_moves },
        { "Hachage de Zobrist",                test_zobrist },
        { "Défis tactiques",                   test_puzzles },
        { "Alpha-Bêta suspendable",            test_resumable_search },
        { "Niveaux d'IA",                      test_agents },
    };
    printf("Tests unitaires de PENTAGO AI\n");
    for (size_t i = 0; i < sizeof SUITE / sizeof SUITE[0]; i++) {
        const int checks = g_checks, failures = g_failures;
        SUITE[i].run();
        printf("  [%s] %s (%d vérifications)\n",
               g_failures == failures ? " OK " : "FAIL", SUITE[i].name, g_checks - checks);
    }
    printf("%d vérifications, %d échec(s)\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
