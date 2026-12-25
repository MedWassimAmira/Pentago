/* ============================================================================
 * bitboard.c — Tables précalculées et recherche des cases gagnantes
 * ----------------------------------------------------------------------------
 * Un quadrant 3x3 n'a que 2^9 = 512 motifs : on calcule une fois pour toutes
 * leur image par rotation, puis chaque rotation n'est plus qu'une lecture.
 * ========================================================================== */
#include "bitboard.h"

uint16_t  ROT_TABLE[2][512];
const int QUAD_SHIFT[QUAD_COUNT] = { 0, 3, 18, 21 };
uint64_t  LINES[LINE_COUNT];
int       LINE_STEP[LINE_COUNT];

/* Les 4 directions d'alignement et leurs cases de départ. */
static const struct { int step; uint64_t starts; } DIRECTIONS[4] = {
    { 1, MASK_H }, { 6, MASK_V }, { 7, MASK_DIAG_DOWN }, { 5, MASK_DIAG_UP }
};

/* Rotation horaire dans un bloc 3x3 : (ligne, col) -> (col, 2 - ligne). */
static void init_rotations(void)
{
    for (unsigned pattern = 0; pattern < 512; pattern++) {
        unsigned cw = 0, ccw = 0;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                if (!(pattern >> (r * 3 + c) & 1u)) continue;
                cw  |= 1u << (c * 3 + (2 - r));
                ccw |= 1u << ((2 - c) * 3 + r);
            }
        }
        ROT_TABLE[ROT_CW][pattern]  = (uint16_t)cw;
        ROT_TABLE[ROT_CCW][pattern] = (uint16_t)ccw;
    }
}

/* Énumère les 32 lignes de 5 cases (utilisées par l'heuristique et l'UI). */
static void init_lines(void)
{
    int n = 0;
    for (int d = 0; d < 4; d++) {
        for (uint64_t s = DIRECTIONS[d].starts; s; s &= s - 1) {
            uint64_t line = 0;
            for (int k = 0; k < 5; k++)
                line |= BIT(lowest_bit(s) + k * DIRECTIONS[d].step);
            LINE_STEP[n] = DIRECTIONS[d].step;
            LINES[n++]   = line;
        }
    }
}

void bitboard_init(void)
{
    init_rotations();
    init_lines();
}

/* Cases qui, si on les ajoutait à `b`, formeraient un alignement de 5.
 * Pour chaque direction et chaque « trou » k (0..4), on cherche les départs
 * dont les 4 autres cases sont occupées. Le résultat peut contenir des cases
 * déjà prises : l'appelant le filtre avec les cases vides. */
uint64_t bitboard_winning_cells(uint64_t b)
{
    uint64_t cells = 0;
    for (int d = 0; d < 4; d++) {
        const int s = DIRECTIONS[d].step;
        const uint64_t b0 = b & DIRECTIONS[d].starts, m = DIRECTIONS[d].starts;
        const uint64_t b1 = b >> s, b2 = b >> (2 * s);
        const uint64_t b3 = b >> (3 * s), b4 = b >> (4 * s);
        const uint64_t b01 = b0 & b1, b34 = b3 & b4;

        cells |= (m & b1 & b2 & b34);                /* trou en position 0 */
        cells |= (b0 & b2 & b34) << s;               /* trou en position 1 */
        cells |= (b01 & b34)     << (2 * s);         /* trou en position 2 */
        cells |= (b01 & b2 & b4) << (3 * s);         /* trou en position 3 */
        cells |= (b01 & b2 & b3) << (4 * s);         /* trou en position 4 */
    }
    return cells;
}

/* Ensemble des billes appartenant à au moins un alignement complet. */
uint64_t bitboard_five_cells(uint64_t b)
{
    uint64_t cells = 0;
    for (int i = 0; i < LINE_COUNT; i++)
        if ((b & LINES[i]) == LINES[i]) cells |= LINES[i];
    return cells;
}

/* Où se retrouve une case après la rotation d'un quadrant ? */
int bitboard_rotate_cell(int cell, int quad, int dir)
{
    return lowest_bit(quad_rotate(BIT(cell), quad, dir));
}
