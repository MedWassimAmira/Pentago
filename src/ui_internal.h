/* ============================================================================
 * ui_internal.h — État de l'interface et fonctions partagées par ses modules
 * ----------------------------------------------------------------------------
 *   ui.c        contrôleur : boucle principale, tours de jeu, clavier
 *   ui_draw.c   primitives : textes, boutons, cartes, textures de billes
 *   ui_board.c  plateau : géométrie, animations, souris, Vision IA
 *   ui_panel.c  écrans et panneaux : accueil, partie, revue, défis, arène
 *   ui_audio.c  sons synthétisés en mémoire
 * ========================================================================== */
#ifndef PENTAGO_UI_INTERNAL_H
#define PENTAGO_UI_INTERNAL_H

#include "agent.h"
#include "benchmark.h"
#include "bitboard.h"
#include "puzzles.h"
#include "rules.h"
#include "theme.h"

typedef enum { SCREEN_HOME, SCREEN_GAME, SCREEN_REVIEW, SCREEN_PUZZLE,
               SCREEN_ARENA } Screen;
typedef enum { MODE_VS_AI, MODE_TWO_PLAYERS } GameMode;
typedef enum { ANIM_NONE, ANIM_PLACE, ANIM_PAUSE, ANIM_ROTATE } AnimKind;
typedef enum { SOUND_TICK, SOUND_PLACE, SOUND_ROTATE, SOUND_WIN, SOUND_COUNT } SoundId;
typedef enum { FONT_TEXT, FONT_BOLD } FontId;
typedef enum { BUTTON_PLAIN, BUTTON_PRIMARY, BUTTON_ACTIVE, BUTTON_DISABLED } ButtonStyle;

/* Ce que montre le plateau, animations comprises. `shown` peut être en retard
 * d'une rotation sur la partie : le coup n'est validé qu'une fois animé. */
typedef struct {
    Board    shown;
    AnimKind anim;
    float    time;               /* temps écoulé dans l'animation            */
    Move     move;               /* coup en cours d'animation                */
    bool     rotation_known;     /* faux si l'humain doit encore choisir     */
    bool     choosing_rotation;  /* phase 2 : on attend le choix du joueur   */
    int      hover_cell, hover_quad, hover_dir;            /* -1 = aucun     */
    float    tilt[QUAD_COUNT];   /* légère inclinaison d'aperçu, en degrés   */
    int      last_cell, last_quad;
    uint64_t win_cells;          /* billes à célébrer                        */
    double   win_time;
} BoardView;

#define PARTICLE_COUNT 90
typedef struct { Vector2 pos, vel; float life, size; } Particle;

typedef struct {
    /* Réglages */
    Screen   screen;
    int      theme;
    bool     sound_on;
    GameMode mode;
    Level    level;
    Player   human;

    /* Partie en cours */
    GameState game;
    BoardView view;
    Agent     ai;
    bool      ai_created, ai_thinking;
    AIStats   shown_stats;       /* dernière télémétrie affichée             */
    char      stats_title[48];
    float     eval_target, eval_shown;     /* chances de Perle               */
    char      message[256];

    /* Analyste : un MCTS qui observe la partie (Vision IA, indice, revue). */
    Mcts      analyst;
    bool      analyst_ok, analyst_busy;
    bool      vision;
    Heatmap   heat;
    bool      heat_ready;
    double    heat_time;
    int       hint_cell;         /* -1 = pas d'indice affiché                */
    Move      hint_move;

    /* Revue de partie */
    int       review_ply, review_done;
    float     review_eval[CELL_COUNT + 1];
    int       blunder;           /* coup de la plus grosse erreur, ou -1     */
    float     blunder_loss;

    /* Défis */
    int       puzzle, attempts, puzzle_hints;
    double    puzzle_reset;      /* instant de remise en place après échec   */
    bool      solved[PUZZLE_COUNT];

    /* Arène */
    Arena    *arena;
    bool      arena_running, arena_fast, arena_saved;
    int       arena_games, arena_budget;
    double    arena_hold;        /* pause sur la position finale             */

    /* Rendu */
    Camera2D  camera;
    Vector2   mouse;             /* souris dans le repère virtuel            */
    Particle  particles[PARTICLE_COUNT];
    double    now;
    bool      quit;
} App;

/* --- ui.c : actions déclenchées par les boutons --------------------------- */
const Theme *theme_of(const App *app);
void app_go_home(App *app);
void app_new_game(App *app);
void app_undo(App *app);
void app_hint(App *app);
void app_toggle_vision(App *app);
void app_start_review(App *app);
void app_review_goto(App *app, int ply);
void app_open_puzzle(App *app, int index);
void app_open_arena(App *app);
void app_arena_start(App *app);
void app_arena_stop(App *app);
void app_commit_move(App *app, Move m);       /* appelée en fin d'animation  */
bool app_human_turn(const App *app);

/* --- ui_draw.c ------------------------------------------------------------- */
void  draw_init(void);
void  draw_shutdown(void);
void  ui_text(const App *app, const char *s, float x, float y, float size,
              FontId font, Color color);
void  ui_text_center(const App *app, const char *s, float cx, float cy, float size,
                     FontId font, Color color);
void  ui_text_right(const App *app, const char *s, float right, float y, float size,
                    FontId font, Color color);
float ui_text_width(const App *app, const char *s, float size, FontId font);
float ui_text_wrap(const App *app, const char *s, Rectangle box, float size,
                   FontId font, Color color);            /* renvoie la hauteur */
void  ui_card(const App *app, Rectangle r);
void  ui_round_rect(Rectangle r, float radius, Color fill);
void  ui_round_border(Rectangle r, float radius, float thick, Color color);
bool  ui_button(App *app, Rectangle r, const char *label, ButtonStyle style);
void  ui_arc_arrow(Vector2 center, float radius, float from, float to,
                   float thick, Color color);
void  ui_rotation_icon(Vector2 center, float radius, int dir, Color color);
void  ui_stone(const App *app, Vector2 center, float radius, Player p, float alpha);
void  ui_soft_shadow(Vector2 center, float radius, float alpha);
Color ui_mix(Color a, Color b, float t);

/* --- ui_board.c ------------------------------------------------------------ */
void    board_sync(App *app, Board b);         /* affiche b sans animation   */
void    board_begin_move(App *app, Move m, bool rotation_known);
void    board_begin_rotation(App *app, int quad, int dir);
void    board_cancel_draft(App *app);
void    board_celebrate(App *app, uint64_t cells);
void    board_update(App *app, float dt);
void    board_input(App *app);                 /* clics du joueur humain     */
void    board_draw(App *app);
Vector2 board_cell_center(int cell);

/* --- ui_panel.c ------------------------------------------------------------ */
void panel_draw_header(App *app);
void panel_draw_home(App *app);
void panel_draw_game(App *app);
void panel_draw_review(App *app);
void panel_draw_puzzle(App *app);
void panel_draw_arena(App *app);

/* --- ui_audio.c ------------------------------------------------------------ */
void audio_init(void);
void audio_shutdown(void);
void audio_play(const App *app, SoundId id);

#endif
