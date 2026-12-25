/* ============================================================================
 * bitboard.h — Opérations bit-à-bit sur le plateau
 * ----------------------------------------------------------------------------
 * Rôle    : détecter un alignement et tourner un quadrant en temps constant.
 * Entrées : des entiers uint64_t dont les 36 bits de poids faible = les cases.
 * Concept : tester 32 lignes gagnantes revient à quelques décalages + ET.
 *
 *      colonnes 0  1  2 | 3  4  5
 *   ligne 0   [ 0  1  2 | 3  4  5]      Q0 | Q1
 *   ligne 1   [ 6  7  8 | 9 10 11]     ----+----
 *   ...                                 Q2 | Q3
 * ========================================================================== */
#ifndef PENTAGO_BITBOARD_H
#define PENTAGO_BITBOARD_H

#include "types.h"

/* Cases de départ possibles d'une ligne de 5, pour chaque direction. */
#define MASK_H         0x0C30C30C3ULL   /* colonnes 0..1 de chaque ligne  */
#define MASK_V         0xFFFULL         /* lignes 0..1                    */
#define MASK_DIAG_DOWN 0xC3ULL          /* (0,0) (0,1) (1,0) (1,1)        */
#define MASK_DIAG_UP   0xC30ULL         /* (0,4) (0,5) (1,4) (1,5)        */

#define LINE_COUNT     32               /* 12 horiz. + 12 vert. + 8 diag. */
#define QUAD_CENTERS   ((1ULL << 7) | (1ULL << 10) | (1ULL << 25) | (1ULL << 28))
#define BIT(cell)      (1ULL << (cell))

/* Tables précalculées par bitboard_init(). */
extern uint16_t  ROT_TABLE[2][512];       /* [RotDir][motif 3x3 sur 9 bits]  */
extern const int QUAD_SHIFT[QUAD_COUNT];  /* case haut-gauche de chaque quad */
extern uint64_t  LINES[LINE_COUNT];       /* les 32 lignes gagnantes         */
extern int       LINE_STEP[LINE_COUNT];   /* direction : 1, 6, 7 ou 5        */

void     bitboard_init(void);
uint64_t bitboard_winning_cells(uint64_t b);    /* cases qui complètent un 5 */
uint64_t bitboard_five_cells(uint64_t b);       /* billes des lignes de 5    */
int      bitboard_rotate_cell(int cell, int quad, int dir);

static inline int popcount64(uint64_t b)   { return __builtin_popcountll(b); }
static inline int lowest_bit(uint64_t b)   { return __builtin_ctzll(b); }
static inline int cell_quadrant(int cell)
{
    return (cell / 6 / 3) * 2 + (cell % 6) / 3;
}

/* Cinq bits consécutifs espacés de `step`, à partir d'un départ autorisé. */
static inline bool five_in_direction(uint64_t b, int step, uint64_t mask)
{
    return (b & (b >> step) & (b >> (2 * step)) & (b >> (3 * step))
              & (b >> (4 * step)) & mask) != 0;
}

/* Vrai si le joueur possède un alignement de 5 : O(1), aucune boucle. */
static inline bool has_five(uint64_t b)
{
    return five_in_direction(b, 1, MASK_H)
        || five_in_direction(b, 6, MASK_V)
        || five_in_direction(b, 7, MASK_DIAG_DOWN)
        || five_in_direction(b, 5, MASK_DIAG_UP);
}

/* Extrait un quadrant : 3 lignes de 3 bits rassemblées en un motif de 9 bits. */
static inline unsigned quad_extract(uint64_t b, int quad)
{
    uint64_t x = b >> QUAD_SHIFT[quad];
    return (unsigned)((x & 07) | ((x >> 3) & 070) | ((x >> 6) & 0700));
}

/* Opération inverse : replace un motif de 9 bits à sa position sur le plateau. */
static inline uint64_t quad_deposit(unsigned pattern, int quad)
{
    uint64_t p = pattern;
    return ((p & 07) | ((p & 070) << 3) | ((p & 0700) << 6)) << QUAD_SHIFT[quad];
}

/* Rotation de 90° d'un quadrant : extraire, consulter la table, réinsérer. */
static inline uint64_t quad_rotate(uint64_t b, int quad, int dir)
{
    unsigned rotated = ROT_TABLE[dir][quad_extract(b, quad)];
    return (b & ~quad_deposit(0x1FF, quad)) | quad_deposit(rotated, quad);
}

#endif
