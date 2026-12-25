/* ============================================================================
 * theme.h — Palettes et constantes de mise en page
 * ----------------------------------------------------------------------------
 * Toutes les couleurs de l'interface sont ici : changer de thème revient à
 * changer un indice. Les coordonnées sont exprimées dans un repère virtuel de
 * 1280 x 760, agrandi ensuite à la taille réelle de la fenêtre.
 * ========================================================================== */
#ifndef PENTAGO_THEME_H
#define PENTAGO_THEME_H

#include <raylib.h>

typedef struct {
    const char *name;
    Color background, card, border;        /* fond, panneaux, filets         */
    Color quad, quad_edge, socket;         /* quadrant, reflet, alvéole      */
    Color text, muted;                     /* texte principal / secondaire   */
    Color accent, on_accent;               /* or : sélection, victoire       */
    Color stone[2];                        /* billes Perle et Obsidienne     */
    Color mark[2];                         /* repère du dernier coup         */
    Color good, neutral, danger;           /* dégradé de la Vision IA        */
    float shadow;                          /* opacité des ombres             */
} Theme;

#define THEME_COUNT 2

static const Theme THEMES[THEME_COUNT] = {
    {
        .name = "Obsidienne & Or",
        .background = { 0x0E, 0x11, 0x17, 255 }, .card = { 0x16, 0x1B, 0x26, 255 },
        .border     = { 0x2A, 0x32, 0x44, 255 },
        .quad       = { 0x1E, 0x25, 0x34, 255 }, .quad_edge = { 0x34, 0x3E, 0x54, 255 },
        .socket     = { 0x12, 0x17, 0x21, 255 },
        .text       = { 0xF2, 0xF0, 0xEA, 255 }, .muted = { 0x97, 0xA1, 0xB5, 255 },
        .accent     = { 0xE5, 0xB9, 0x5C, 255 }, .on_accent = { 0x1A, 0x14, 0x08, 255 },
        .stone      = { { 0xF5, 0xF0, 0xE6, 255 }, { 0x2B, 0x9F, 0xE6, 255 } },
        .mark       = { { 0xC8, 0x94, 0x2E, 255 }, { 0xFF, 0xE2, 0x9A, 255 } },
        .good       = { 0x10, 0xB9, 0x81, 255 }, .neutral = { 0xF5, 0x9E, 0x0B, 255 },
        .danger     = { 0xEF, 0x44, 0x44, 255 }, .shadow = 0.55f,
    },
    {
        .name = "Bois Scandinave",
        .background = { 0xF4, 0xEF, 0xE6, 255 }, .card = { 0xFF, 0xFB, 0xF4, 255 },
        .border     = { 0xDD, 0xD0, 0xBB, 255 },
        .quad       = { 0xD8, 0xB8, 0x92, 255 }, .quad_edge = { 0xEB, 0xD3, 0xB3, 255 },
        .socket     = { 0xB4, 0x8D, 0x65, 255 },
        .text       = { 0x3A, 0x28, 0x1B, 255 }, .muted = { 0x7D, 0x66, 0x52, 255 },
        .accent     = { 0x6E, 0x4B, 0x32, 255 }, .on_accent = { 0xFF, 0xF8, 0xEC, 255 },
        .stone      = { { 0xFB, 0xF6, 0xEA, 255 }, { 0x2C, 0x2B, 0x31, 255 } },
        .mark       = { { 0x6E, 0x4B, 0x32, 255 }, { 0xF0, 0xD2, 0xA8, 255 } },
        .good       = { 0x0E, 0x8F, 0x64, 255 }, .neutral = { 0xD9, 0x82, 0x06, 255 },
        .danger     = { 0xD0, 0x33, 0x33, 255 }, .shadow = 0.28f,
    },
};

/* --- Repère virtuel -------------------------------------------------------- */
#define UI_WIDTH      1280.0f
#define UI_HEIGHT     760.0f
#define HEADER_HEIGHT 60.0f

/* --- Plateau --------------------------------------------------------------- */
#define BOARD_CX      386.0f
#define BOARD_CY      408.0f
#define QUAD_SIZE     272.0f
#define QUAD_GAP      20.0f
#define CELL_PITCH    82.0f
#define STONE_RADIUS  33.0f
#define ARROW_RADIUS  178.0f        /* arcs de rotation autour d'un quadrant */

/* --- Panneau latéral ------------------------------------------------------- */
#define PANEL_X       776.0f
#define PANEL_W       472.0f
#define PANEL_Y       76.0f

/* --- Durées des animations (secondes) -------------------------------------- */
#define TIME_PLACE    0.24f
#define TIME_PAUSE    0.16f
#define TIME_ROTATE   0.32f

#endif
