/* ============================================================================
 * main.c — Point d'entrée
 * ----------------------------------------------------------------------------
 *   ./pentago                    interface graphique
 *   ./pentago --test             tests unitaires
 *   ./pentago --bench N [ms]     N parties IA contre IA, ms par coup (200)
 * Compilé avec PENTAGO_NO_GUI, le programme ne dépend plus de Raylib.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "benchmark.h"
#include "bitboard.h"
#include "tests.h"
#include "zobrist.h"
#ifndef PENTAGO_NO_GUI
#include "ui.h"
#endif
#ifdef _WIN32
#include <windows.h>        /* SetConsoleOutputCP : accents dans la console */
#endif

static int print_usage(const char *program, int code)
{
    printf("PENTAGO AI - Med Wassim Amira & Mohamed Kallel\n\n"
           "  %s                  interface graphique\n"
           "  %s --test           tests unitaires\n"
           "  %s --bench N [ms]   N parties MCTS contre Alpha-Beta\n"
           "                      (1 a %d parties, 200 ms par coup par defaut)\n",
           program, program, program, ARENA_MAX_GAMES);
    return code;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    bitboard_init();
    zobrist_init();

    if (argc >= 2 && strcmp(argv[1], "--test") == 0) return tests_run();
    if (argc >= 2 && strcmp(argv[1], "--help") == 0) return print_usage(argv[0], 0);
    if (argc >= 2 && strcmp(argv[1], "--bench") == 0) {
        const int    games  = argc >= 3 ? atoi(argv[2]) : 20;
        const double budget = argc >= 4 ? atof(argv[3]) : 200.0;
        if (games < 1 || games > ARENA_MAX_GAMES || budget < 1)
            return print_usage(argv[0], 2);
        return benchmark_run(games, budget);
    }
    if (argc >= 2) return print_usage(argv[0], 2);

#ifdef PENTAGO_NO_GUI
    printf("Version console : l'interface graphique n'est pas incluse.\n\n");
    return print_usage(argv[0], 0);
#else
    return ui_run();
#endif
}
