/* ============================================================================
 * zobrist.c — Clés de Zobrist et table de transposition
 * ----------------------------------------------------------------------------
 * Les clés sont issues d'une graine fixe : deux exécutions produisent les
 * mêmes empreintes, ce qui rend les tests et les bugs reproductibles.
 * ========================================================================== */
#include <stdlib.h>
#include "bitboard.h"
#include "zobrist.h"

uint64_t ZOBRIST_QUAD[2][QUAD_COUNT][512];
uint64_t ZOBRIST_SIDE;

uint64_t splitmix64(uint64_t *state)
{
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void zobrist_init(void)
{
    uint64_t seed = 0x50454E5441474FULL;             /* « PENTAGO » en ASCII */

    for (int color = 0; color < 2; color++) {
        for (int q = 0; q < QUAD_COUNT; q++) {
            uint64_t keys[9];
            for (int i = 0; i < 9; i++) keys[i] = splitmix64(&seed);

            /* Empreinte d'un motif = XOR des clés de ses billes. */
            for (unsigned pattern = 0; pattern < 512; pattern++) {
                uint64_t h = 0;
                for (int i = 0; i < 9; i++)
                    if (pattern >> i & 1u) h ^= keys[i];
                ZOBRIST_QUAD[color][q][pattern] = h;
            }
        }
    }
    ZOBRIST_SIDE = splitmix64(&seed);
}

uint64_t zobrist_hash(const Board *b)
{
    uint64_t h = (b->side == OBSIDIAN) ? ZOBRIST_SIDE : 0;
    for (int q = 0; q < QUAD_COUNT; q++) {
        h ^= ZOBRIST_QUAD[PEARL][q][quad_extract(b->stones[PEARL], q)];
        h ^= ZOBRIST_QUAD[OBSIDIAN][q][quad_extract(b->stones[OBSIDIAN], q)];
    }
    return h;
}

bool tt_create(TransTable *tt, int log2_size)
{
    size_t size = (size_t)1 << log2_size;
    tt->entries = malloc(size * sizeof *tt->entries);
    tt->mask    = size - 1;
    if (!tt->entries) return false;
    tt_clear(tt);
    return true;
}

void tt_destroy(TransTable *tt)
{
    free(tt->entries);
    tt->entries = NULL;
}

void tt_clear(TransTable *tt)
{
    const TTEntry empty = { .depth = -1 };
    for (size_t i = 0; i <= tt->mask; i++) tt->entries[i] = empty;
}

TTEntry *tt_probe(const TransTable *tt, uint64_t key)
{
    TTEntry *e = &tt->entries[key & tt->mask];
    return (e->depth >= 0 && e->key == key) ? e : NULL;
}

/* Politique simple « toujours remplacer » : adaptée à l'approfondissement
 * itératif, où l'information la plus récente est aussi la plus profonde. */
void tt_store(TransTable *tt, uint64_t key, int depth, int score,
              TTFlag flag, Move move)
{
    TTEntry *e = &tt->entries[key & tt->mask];
    e->key   = key;
    e->score = score;
    e->move  = move;
    e->depth = (int8_t)depth;
    e->flag  = (uint8_t)flag;
}
