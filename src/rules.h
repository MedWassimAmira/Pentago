/* ============================================================================
 * rules.h — Règles officielles du Pentago
 * ----------------------------------------------------------------------------
 * Rôle    : légalité, exécution/annulation d'un coup, résultat d'une partie,
 *           génération des coups sans doublons.
 * Règles  : pose + rotation obligatoire ; victoire immédiate à la pose ;
 *           double alignement = nul ; plateau plein sans alignement = nul.
 * ========================================================================== */
#ifndef PENTAGO_RULES_H
#define PENTAGO_RULES_H

#include <stddef.h>
#include "types.h"

/* --- Plateau -------------------------------------------------------------- */
Board  board_empty(void);
Result rules_result(const Board *b);
bool   rules_is_legal(const Board *b, Move m);
Board  rules_apply(Board b, Move m);        /* joue un coup, change le trait */
Board  rules_undo(Board b, Move m);         /* opération exactement inverse  */

/* Coups légaux. Si `unique`, deux coups menant à la même position ne sont
 * gardés qu'une fois. Renvoie le nombre de coups écrits dans `out`. */
int    rules_generate(const Board *b, Move out[MAX_MOVES], bool unique);

/* Le joueur au trait peut-il gagner tout de suite ? (`out` peut être NULL) */
bool   rules_find_win(const Board *b, Move *out);

/* --- Partie avec historique ----------------------------------------------- */
void   game_reset(GameState *g, Board start);
bool   game_play(GameState *g, Move m, float eval_pearl);
bool   game_undo(GameState *g);

/* --- Notation humaine : « C3 + Q1 horaire » (A1 = coin haut-gauche) ------- */
void   move_to_text(Move m, char *buf, size_t size);

#endif
