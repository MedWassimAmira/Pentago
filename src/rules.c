/* ============================================================================
 * rules.c — Règles officielles du Pentago
 * ----------------------------------------------------------------------------
 * Un plateau ne pèse que 24 octets : on le passe par valeur, ce qui rend les
 * fonctions pures et évite toute gestion d'annulation dans les recherches.
 * ========================================================================== */
#include <stdio.h>
#include "bitboard.h"
#include "rules.h"
#include "zobrist.h"

Board board_empty(void)
{
    return (Board){ .stones = { 0, 0 }, .side = PEARL };
}

Result rules_result(const Board *b)
{
    const bool pearl    = has_five(b->stones[PEARL]);
    const bool obsidian = has_five(b->stones[OBSIDIAN]);

    if (pearl && obsidian) return RESULT_DRAW;      /* double alignement */
    if (pearl)             return RESULT_PEARL;
    if (obsidian)          return RESULT_OBSIDIAN;
    if ((b->stones[PEARL] | b->stones[OBSIDIAN]) == FULL_BOARD)
        return RESULT_DRAW;                         /* plateau plein */
    return RESULT_ONGOING;
}

bool rules_is_legal(const Board *b, Move m)
{
    if (m.cell >= CELL_COUNT || m.quad >= QUAD_COUNT || m.dir > ROT_CCW)
        return false;
    if ((b->stones[PEARL] | b->stones[OBSIDIAN]) & BIT(m.cell)) return false;

    /* La rotation est omise si, et seulement si, la pose aligne 5 billes. */
    const bool wins_now = has_five(b->stones[b->side] | BIT(m.cell));
    return (m.skip_rot != 0) == wins_now;
}

Board rules_apply(Board b, Move m)
{
    b.stones[b.side] |= BIT(m.cell);                             /* phase 1 */
    if (!m.skip_rot) {                                           /* phase 2 */
        b.stones[PEARL]    = quad_rotate(b.stones[PEARL],    m.quad, m.dir);
        b.stones[OBSIDIAN] = quad_rotate(b.stones[OBSIDIAN], m.quad, m.dir);
    }
    b.side = opponent(b.side);
    return b;
}

Board rules_undo(Board b, Move m)
{
    b.side = opponent(b.side);
    if (!m.skip_rot) {
        const int back = (m.dir == ROT_CW) ? ROT_CCW : ROT_CW;
        b.stones[PEARL]    = quad_rotate(b.stones[PEARL],    m.quad, back);
        b.stones[OBSIDIAN] = quad_rotate(b.stones[OBSIDIAN], m.quad, back);
    }
    b.stones[b.side] &= ~BIT(m.cell);
    return b;
}

/* ---------------------------------------------------------------------------
 * Génération des coups
 * ------------------------------------------------------------------------- */

/* Petit ensemble d'empreintes (adressage ouvert) pour repérer les doublons. */
#define SET_SIZE 1024                 /* > 3 x 288 : très peu de collisions */

static bool set_insert(uint64_t set[SET_SIZE], uint64_t key)
{
    key |= 1;                                     /* 0 signifie « vide » */
    unsigned i = (unsigned)(key >> 54);
    while (set[i] && set[i] != key) i = (i + 1) % SET_SIZE;
    if (set[i] == key) return false;
    set[i] = key;
    return true;
}

int rules_generate(const Board *b, Move out[MAX_MOVES], bool unique)
{
    uint64_t  seen[SET_SIZE] = { 0 };
    const uint64_t empty = ~(b->stones[PEARL] | b->stones[OBSIDIAN]) & FULL_BOARD;
    int n = 0;

    for (uint64_t cells = empty; cells; cells &= cells - 1) {
        Board placed = *b;
        const int cell = lowest_bit(cells);
        placed.stones[b->side] |= BIT(cell);

        const uint64_t base = unique ? zobrist_hash(&placed) : 0;

        if (has_five(placed.stones[b->side])) {   /* victoire immédiate */
            if (unique && !set_insert(seen, base)) continue;
            out[n++] = (Move){ .cell = (uint8_t)cell, .skip_rot = 1 };
            continue;
        }

        for (int q = 0; q < QUAD_COUNT; q++) {
            const unsigned p = quad_extract(placed.stones[PEARL], q);
            const unsigned o = quad_extract(placed.stones[OBSIDIAN], q);
            for (int dir = ROT_CW; dir <= ROT_CCW; dir++) {
                /* Empreinte après rotation : seul le quadrant q change. */
                if (unique) {
                    const uint64_t key = base
                        ^ ZOBRIST_QUAD[PEARL][q][p]
                        ^ ZOBRIST_QUAD[PEARL][q][ROT_TABLE[dir][p]]
                        ^ ZOBRIST_QUAD[OBSIDIAN][q][o]
                        ^ ZOBRIST_QUAD[OBSIDIAN][q][ROT_TABLE[dir][o]];
                    if (!set_insert(seen, key)) continue;
                }
                out[n++] = (Move){ (uint8_t)cell, (uint8_t)q, (uint8_t)dir, 0 };
            }
        }
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * Victoire en un coup
 * ------------------------------------------------------------------------- */

/* Au lieu de jouer les 288 coups, on renverse le problème : pour chacune des
 * 8 rotations, on tourne d'abord le plateau, puis on cherche les cases qui
 * complètent un alignement. La case trouvée est ramenée à sa position
 * d'avant rotation. Coût : 9 tests au lieu de 288. */
bool rules_find_win(const Board *b, Move *out)
{
    const uint64_t own = b->stones[b->side];
    const uint64_t opp = b->stones[opponent(b->side)];
    if (popcount64(own) < 4) return false;         /* il faut 5 billes */

    /* 1) La pose seule suffit. */
    const uint64_t direct = bitboard_winning_cells(own) & ~(own | opp) & FULL_BOARD;
    if (direct) {
        if (out) *out = (Move){ .cell = (uint8_t)lowest_bit(direct), .skip_rot = 1 };
        return true;
    }

    /* 2) Pose puis rotation. */
    for (int q = 0; q < QUAD_COUNT; q++) {
        for (int dir = ROT_CW; dir <= ROT_CCW; dir++) {
            const uint64_t own_r = quad_rotate(own, q, dir);
            const uint64_t opp_r = quad_rotate(opp, q, dir);
            if (has_five(opp_r)) continue;         /* au mieux un nul */

            uint64_t cells = ~(own_r | opp_r) & FULL_BOARD;
            if (!has_five(own_r)) cells &= bitboard_winning_cells(own_r);
            if (!cells) continue;

            if (out) {
                const int back = (dir == ROT_CW) ? ROT_CCW : ROT_CW;
                const int cell = bitboard_rotate_cell(lowest_bit(cells), q, back);
                *out = (Move){ (uint8_t)cell, (uint8_t)q, (uint8_t)dir, 0 };
            }
            return true;
        }
    }
    return false;
}

/* ---------------------------------------------------------------------------
 * Partie avec historique
 * ------------------------------------------------------------------------- */
void game_reset(GameState *g, Board start)
{
    g->board  = start;
    g->result = rules_result(&start);
    g->length = 0;
}

bool game_play(GameState *g, Move m, float eval_pearl)
{
    if (g->result != RESULT_ONGOING || g->length >= CELL_COUNT) return false;
    if (!rules_is_legal(&g->board, m)) return false;

    g->history[g->length++] = (HistoryEntry){ g->board, m, eval_pearl };
    g->board  = rules_apply(g->board, m);
    g->result = rules_result(&g->board);
    return true;
}

bool game_undo(GameState *g)
{
    if (g->length == 0) return false;
    g->length--;
    g->board  = rules_undo(g->board, g->history[g->length].move);
    g->result = RESULT_ONGOING;
    return true;
}

void move_to_text(Move m, char *buf, size_t size)
{
    const char col = (char)('A' + m.cell % 6);
    const int  row = m.cell / 6 + 1;
    if (m.skip_rot) snprintf(buf, size, "%c%d (gagne)", col, row);
    else snprintf(buf, size, "%c%d + Q%d %s", col, row, m.quad,
                  m.dir == ROT_CW ? "horaire" : "antihoraire");
}
