/* ============================================================================
 * puzzles.c — Les cinq défis tactiques
 * ----------------------------------------------------------------------------
 * Les positions s'écrivent en clair : une chaîne par ligne du plateau, de haut
 * en bas. Chaque solution unique est contrôlée par `./pentago --test`.
 * ========================================================================== */
#include "bitboard.h"
#include "puzzles.h"
#include "rules.h"

const Puzzle PUZZLES[PUZZLE_COUNT] = {
    {
        .title = "La pose fatale",
        .goal  = "Gagnez dès la pose, sans même tourner un quadrant.",
        .hint  = "Suivez la grande diagonale qui part du coin haut-droit.",
        .side  = OBSIDIAN,
        .rows  = { "....PO",
                   "O...O.",
                   "O.PO..",
                   "..O..P",
                   "..P.P.",
                   ".P..P." },
        .solution = { .cell = 25, .skip_rot = 1 }                /* B5 */
    },
    {
        .title = "Un quart de tour",
        .goal  = "Victoire forcée en un placement et une rotation.",
        .hint  = "Une colonne de Q0 peut devenir une ligne.",
        .side  = OBSIDIAN,
        .rows  = { ".OP...",
                   "POP.OO",
                   "...O..",
                   "P.....",
                   "P...P.",
                   "OP...." },
        .solution = { .cell = 9, .quad = 0, .dir = ROT_CW }      /* D2 + Q0 */
    },
    {
        .title = "Diagonale cachée",
        .goal  = "Reconstituez une diagonale à cheval sur trois quadrants.",
        .hint  = "La bille à poser voyagera avec Q0.",
        .side  = PEARL,
        .rows  = { "......",
                   "PO....",
                   "O..P..",
                   ".PO.P.",
                   "...OOP",
                   "......" },
        .solution = { .cell = 1, .quad = 0, .dir = ROT_CW }      /* B1 + Q0 */
    },
    {
        .title = "Le piège du nul",
        .goal  = "Une seule solution gagne ; un coup voisin n'offre que le nul.",
        .hint  = "Alignez cinq Perles sans aligner aussi cinq Obsidiennes.",
        .side  = PEARL,
        .rows  = { ".POPOO",
                   "......",
                   ".O.O.P",
                   "..PP.O",
                   ".P..PO",
                   "..P..O" },
        .solution = { .cell = 10, .quad = 1, .dir = ROT_CCW }    /* E2 + Q1 */
    },
    {
        .title = "Double menace imparable",
        .goal  = "Perle gagne au prochain tour quoi que vous fassiez... sauf si "
                 "vous gagnez maintenant.",
        .hint  = "Inutile de défendre. Regardez du côté de Q0.",
        .side  = OBSIDIAN,
        .rows  = { ".OP.OP",
                   "..PP.O",
                   "..PO..",
                   "P.POO.",
                   ".....O",
                   ".P...." },
        .solution = { .cell = 6, .quad = 0, .dir = ROT_CW }      /* A2 + Q0 */
    },
};

Board puzzle_board(const Puzzle *p)
{
    Board b = board_empty();
    b.side = p->side;
    for (int i = 0; i < CELL_COUNT; i++) {
        const char c = p->rows[i / 6][i % 6];
        if (c == 'P') b.stones[PEARL]    |= BIT(i);
        if (c == 'O') b.stones[OBSIDIAN] |= BIT(i);
    }
    return b;
}

/* Un défi est réussi si le coup joué gagne réellement la partie. */
bool puzzle_is_solved_by(const Puzzle *p, Move m)
{
    const Board b = puzzle_board(p);
    if (!rules_is_legal(&b, m)) return false;
    const Board after = rules_apply(b, m);
    return rules_result(&after) == (p->side == PEARL ? RESULT_PEARL : RESULT_OBSIDIAN);
}

int puzzle_count_solutions(const Puzzle *p)
{
    const Board b = puzzle_board(p);
    Move moves[MAX_MOVES];
    const int n = rules_generate(&b, moves, false);
    int solutions = 0;
    for (int i = 0; i < n; i++) solutions += puzzle_is_solved_by(p, moves[i]);
    return solutions;
}
