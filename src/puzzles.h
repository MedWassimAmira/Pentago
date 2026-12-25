/* ============================================================================
 * puzzles.h — Cinq défis tactiques « gagner en un coup »
 * ----------------------------------------------------------------------------
 * Chaque défi possède UNE SEULE solution parmi les 288 coups possibles. Cette
 * propriété est vérifiée par force brute dans la suite de tests (--test).
 * ========================================================================== */
#ifndef PENTAGO_PUZZLES_H
#define PENTAGO_PUZZLES_H

#include "types.h"

#define PUZZLE_COUNT 5

typedef struct {
    const char *title;
    const char *goal;
    const char *hint;
    Player      side;                    /* joueur qui doit trouver le coup */
    const char *rows[BOARD_SIZE];        /* P = Perle, O = Obsidienne       */
    Move        solution;
} Puzzle;

extern const Puzzle PUZZLES[PUZZLE_COUNT];

Board puzzle_board(const Puzzle *p);
bool  puzzle_is_solved_by(const Puzzle *p, Move m);
int   puzzle_count_solutions(const Puzzle *p);    /* force brute */

#endif
