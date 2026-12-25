/* ============================================================================
 * zobrist.h — Hasard déterministe, hachage de Zobrist, table de transposition
 * ----------------------------------------------------------------------------
 * Rôle    : donner une empreinte 64 bits à chaque position et mémoriser les
 *           positions déjà analysées par l'Alpha-Bêta.
 * Concept : empreinte = XOR des clés aléatoires (couleur, case) occupées.
 * Astuce  : on précalcule le XOR de chaque motif de quadrant (512 cas), donc
 *           l'empreinte complète coûte 8 lectures, et une rotation 4.
 * ========================================================================== */
#ifndef PENTAGO_ZOBRIST_H
#define PENTAGO_ZOBRIST_H

#include <stddef.h>
#include "types.h"

/* --- Générateurs pseudo-aléatoires --------------------------------------- */
uint64_t splitmix64(uint64_t *state);     /* sert à initialiser les clés     */

/* xorshift64* : trois décalages et un produit. L'état doit être non nul. */
static inline uint64_t rng_next(uint64_t *state)
{
    uint64_t x = *state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *state = x;
    return x * 0x2545F4914F6CDD1DULL;
}

/* Entier dans [0, n[ sans division (méthode de Lemire). */
static inline uint32_t rng_below(uint64_t *state, uint32_t n)
{
    return (uint32_t)(((rng_next(state) >> 32) * n) >> 32);
}

/* --- Hachage de Zobrist --------------------------------------------------- */
extern uint64_t ZOBRIST_QUAD[2][QUAD_COUNT][512];  /* [couleur][quad][motif] */
extern uint64_t ZOBRIST_SIDE;

void     zobrist_init(void);
uint64_t zobrist_hash(const Board *b);

/* --- Table de transposition ----------------------------------------------- */
typedef enum { TT_EXACT, TT_LOWER, TT_UPPER } TTFlag;

typedef struct {
    uint64_t key;
    int32_t  score;
    Move     move;       /* meilleur coup trouvé : sera essayé en premier    */
    int8_t   depth;      /* profondeur de l'analyse (-1 = case vide)         */
    uint8_t  flag;       /* TTFlag : score exact, minorant ou majorant       */
} TTEntry;

typedef struct {
    TTEntry *entries;
    size_t   mask;       /* taille - 1 (la taille est une puissance de 2)    */
} TransTable;

bool     tt_create(TransTable *tt, int log2_size);
void     tt_destroy(TransTable *tt);
void     tt_clear(TransTable *tt);
TTEntry *tt_probe(const TransTable *tt, uint64_t key);   /* NULL si absente  */
void     tt_store(TransTable *tt, uint64_t key, int depth, int score,
                  TTFlag flag, Move move);

#endif
