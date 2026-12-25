/* ============================================================================
 * ui_panel.c — En-tête, accueil et panneaux latéraux
 * ----------------------------------------------------------------------------
 * Interface « en mode immédiat » : chaque image redessine tout, et un bouton
 * cliqué déclenche directement l'action correspondante de ui.c.
 * ========================================================================== */
#include <math.h>
#include <stdio.h>
#include "ui_internal.h"

static const char *const PLAYER_NAME[2] = { "Perle", "Obsidienne" };

#define PANEL_RIGHT (PANEL_X + PANEL_W)
#define PAD         18.0f

/* ---------------------------------------------------------------------------
 * Briques communes
 * ------------------------------------------------------------------------- */
static void small_stone(const App *app, float x, float y, float r, Player p)
{
    ui_soft_shadow((Vector2){ x + 1, y + 2 }, r * 1.35f, theme_of(app)->shadow);
    ui_stone(app, (Vector2){ x, y }, r, p, 1);
}

/* Écrit un grand nombre de façon lisible : 1 234 567 -> « 1,23 M ». */
static const char *human_number(double v)
{
    const char *text;
    if      (v >= 1e6) text = TextFormat("%.2f M", v / 1e6);
    else if (v >= 1e4) text = TextFormat("%.0f k", v / 1e3);
    else               text = TextFormat("%.0f", v);
    for (char *c = (char *)text; *c; c++) if (*c == '.') *c = ',';
    return text;
}

/* « C3 + Q1 » suivi d'une icône de rotation. Renvoie l'abscisse de fin. */
static float draw_move(const App *app, Move m, float x, float y, float size, Color color)
{
    const char col = (char)('A' + m.cell % 6);
    const char *s = m.skip_rot ? TextFormat("%c%d", col, m.cell / 6 + 1)
                               : TextFormat("%c%d + Q%d", col, m.cell / 6 + 1, m.quad);
    ui_text(app, s, x, y, size, FONT_BOLD, color);
    x += ui_text_width(app, s, size, FONT_BOLD);
    if (m.skip_rot) return x;
    ui_rotation_icon((Vector2){ x + size * 0.62f, y + size * 0.52f }, size * 0.30f, m.dir, color);
    return x + size * 1.1f;
}

/* Titre du tour + consigne de la phase en cours. */
static void draw_turn_card(const App *app, float y, Player side, const char *title,
                           const char *subtitle, bool golden)
{
    const Theme *t = theme_of(app);
    const Rectangle r = { PANEL_X, y, PANEL_W, 74 };
    ui_card(app, r);
    if (golden) ui_round_border(r, 12, 2, t->accent);
    small_stone(app, r.x + 38, r.y + 37, 21, side);
    ui_text(app, title, r.x + 74, r.y + 11, 28, FONT_BOLD, golden ? t->accent : t->text);
    ui_text(app, subtitle, r.x + 74, r.y + 42, 19, FONT_TEXT, t->muted);
}

/* Barre d'évaluation : part de Perle à gauche, d'Obsidienne à droite. */
static void draw_eval_bar(const App *app, float y)
{
    const Theme *t = theme_of(app);
    const float w = app->eval_shown, h = 16;
    const Rectangle bar = { PANEL_X, y + 26, PANEL_W, h };
    const int pearl = (int)lroundf(w * 100);

    ui_text(app, TextFormat("Perle %d %%", pearl), PANEL_X, y, 19, FONT_BOLD, t->text);
    ui_text_right(app, TextFormat("%d %% Obsidienne", 100 - pearl), PANEL_RIGHT, y, 19,
                  FONT_BOLD, t->text);
    ui_round_rect(bar, h / 2, t->stone[OBSIDIAN]);
    const float cut = fmaxf(h, fminf(bar.width - h, bar.width * w));
    if (w > 0.005f)
        ui_round_rect((Rectangle){ bar.x, bar.y, w < 0.995f ? cut : bar.width, h }, h / 2,
                      t->stone[PEARL]);
    ui_round_border(bar, h / 2, 1, t->border);
    DrawRectangleRec((Rectangle){ bar.x + bar.width / 2 - 1, bar.y - 3, 2, h + 6 }, t->accent);
}

static void draw_metric(const App *app, float x, float y, const char *label, const char *value)
{
    const Theme *t = theme_of(app);
    ui_text(app, label, x, y, 16, FONT_TEXT, t->muted);
    ui_text(app, value, x, y + 16, 24, FONT_BOLD, t->text);
}

/* Télémétrie du moteur + progression du budget de réflexion. */
static void draw_brain_card(const App *app, float y, const char *title, bool busy)
{
    const Theme *t = theme_of(app);
    const AIStats *s = &app->shown_stats;
    const Rectangle r = { PANEL_X, y, PANEL_W, 144 };
    const float c1 = r.x + PAD, c2 = c1 + 150, c3 = c2 + 150;
    char ms[24];
    snprintf(ms, sizeof ms, "%.0f ms", s->elapsed_ms);

    ui_card(app, r);
    ui_text(app, "Cerveau IA", c1, y + 9, 19, FONT_BOLD, t->accent);
    ui_text_right(app, title, r.x + r.width - PAD, y + 9, 19, FONT_TEXT, t->muted);

    if (s->iterations) draw_metric(app, c1, y + 36, "Simulations", human_number((double)s->iterations));
    else               draw_metric(app, c1, y + 36, "Nœuds visités", human_number((double)s->nodes));
    draw_metric(app, c2, y + 36, s->iterations ? "Simulations / s" : "Nœuds / s",
                human_number(s->nodes_per_sec));
    draw_metric(app, c3, y + 36, "Temps", ms);
    draw_metric(app, c1, y + 82, "Profondeur", TextFormat("%d", s->depth));
    if (s->iterations) {
        draw_metric(app, c2, y + 82, "Nœuds en mémoire", human_number((double)s->nodes));
    } else {
        draw_metric(app, c2, y + 82, "Coupes alpha-bêta", human_number((double)s->cutoffs));
        draw_metric(app, c3, y + 82, "Table utile", human_number((double)s->tt_hits));
    }
    const Rectangle track = { r.x + PAD, y + 131, r.width - 2 * PAD, 4 };
    ui_round_rect(track, 2, t->border);
    if (s->progress > 0.02f)
        ui_round_rect((Rectangle){ track.x, track.y, track.width * fminf(1, s->progress), 4 }, 2,
                      busy ? t->accent : t->muted);
}

static void draw_top_moves(const App *app, float y, bool visible)
{
    const Theme *t = theme_of(app);
    const AIStats *s = &app->shown_stats;
    const Rectangle r = { PANEL_X, y, PANEL_W, 116 };
    ui_card(app, r);
    ui_text(app, "Coups envisagés", r.x + PAD, y + 9, 19, FONT_BOLD, t->accent);
    if (!visible || s->top_count == 0) {
        ui_text(app, "Activez la Vision IA pour voir l'avis du moteur.", r.x + PAD, y + 52, 18,
                FONT_TEXT, t->muted);
        return;
    }
    for (int i = 0; i < s->top_count; i++) {
        const float line = y + 34 + 26 * (float)i;
        const float w = s->top_winrate[i];
        const Rectangle gauge = { r.x + 210, line + 7, 170, 8 };
        ui_text(app, TextFormat("%d", i + 1), r.x + PAD, line, 20, FONT_TEXT, t->muted);
        draw_move(app, s->top_move[i], r.x + PAD + 24, line, 20, t->text);
        ui_round_rect(gauge, 4, t->border);
        if (w > 0.04f)
            ui_round_rect((Rectangle){ gauge.x, gauge.y, gauge.width * w, 8 }, 4,
                          i == 0 ? t->accent : t->muted);
        ui_text_right(app, TextFormat("%d %%", (int)lroundf(w * 100)), r.x + r.width - PAD,
                      line, 20, FONT_BOLD, t->text);
    }
}

/* Courbe des chances de Perle. `cursor` et `mark` valent -1 si absents. */
static void draw_chart(const App *app, Rectangle r, const float *values, int count,
                       int cursor, int mark)
{
    const Theme *t = theme_of(app);
    ui_card(app, r);
    ui_text(app, "Chances de Perle au fil des coups", r.x + PAD, r.y + 9, 19, FONT_BOLD, t->accent);

    const Rectangle plot = { r.x + 56, r.y + 40, r.width - 56 - PAD, r.height - 54 };
    for (int i = 0; i <= 2; i++) {
        const float gy = plot.y + plot.height * (float)i / 2;
        DrawLineEx((Vector2){ plot.x, gy }, (Vector2){ plot.x + plot.width, gy }, 1, t->border);
        ui_text_right(app, TextFormat("%d %%", 100 - 50 * i), plot.x - 8, gy - 8, 15, FONT_TEXT, t->muted);
    }
    if (count < 2) {
        ui_text_center(app, "La courbe se dessine pendant la partie.", plot.x + plot.width / 2,
                       plot.y + plot.height * 0.25f, 17, FONT_TEXT, t->muted);
        return;
    }
    const float step = plot.width / fmaxf(10, (float)count - 1);
    Vector2 previous = { 0 };
    for (int i = 0; i < count; i++) {
        const Vector2 p = { plot.x + step * (float)i, plot.y + plot.height * (1 - values[i]) };
        if (i) DrawLineEx(previous, p, 2.5f, t->accent);
        previous = p;
    }
    DrawCircleV(previous, 4, t->accent);
    if (mark >= 0 && mark < count) {
        const Vector2 p = { plot.x + step * (float)mark, plot.y + plot.height * (1 - values[mark]) };
        DrawRing(p, 5, 8, 0, 360, 32, t->danger);
    }
    if (cursor >= 0 && cursor < count) {
        const float cx = plot.x + step * (float)cursor;
        DrawLineEx((Vector2){ cx, plot.y - 4 }, (Vector2){ cx, plot.y + plot.height + 4 }, 1.5f, t->text);
        DrawCircleV((Vector2){ cx, plot.y + plot.height * (1 - values[cursor]) }, 5, t->text);
    }
}

/* Bande de texte sous les cartes : indice, confirmation, erreur. */
static void draw_message(const App *app, float y)
{
    if (!app->message[0]) return;
    ui_text_wrap(app, app->message, (Rectangle){ PANEL_X + 2, y, PANEL_W - 4, 40 }, 18,
                 FONT_TEXT, theme_of(app)->text);
}

/* ---------------------------------------------------------------------------
 * En-tête
 * ------------------------------------------------------------------------- */
void panel_draw_header(App *app)
{
    const Theme *t = theme_of(app);
    const float y = 12, h = 36;
    ui_text(app, "PENTAGO", 32, 14, 32, FONT_BOLD, t->text);
    ui_text(app, "AI", 34 + ui_text_width(app, "PENTAGO ", 32, FONT_BOLD), 14, 32, FONT_BOLD, t->accent);

    /* De droite à gauche dans l'ordre de lecture : réglages puis écrans. */
    float x = 246;
    if (ui_button(app, (Rectangle){ x, y, 92, h }, "Accueil", BUTTON_PLAIN)) { app_go_home(app); return; }
    x += 100;
    if (ui_button(app, (Rectangle){ x, y, 158, h },
                  app->mode == MODE_VS_AI ? "Contre l'IA" : "Deux joueurs",
                  app->screen == SCREEN_GAME ? BUTTON_ACTIVE : BUTTON_PLAIN)) {
        if (app->screen == SCREEN_GAME) app->mode = app->mode == MODE_VS_AI ? MODE_TWO_PLAYERS : MODE_VS_AI;
        app_new_game(app);
    }
    x += 166;
    const bool vs_ai = app->mode == MODE_VS_AI && app->screen == SCREEN_GAME;
    if (ui_button(app, (Rectangle){ x, y, 190, h }, TextFormat("IA : %s", LEVELS[app->level].name),
                  vs_ai && !app->ai_thinking ? BUTTON_PLAIN : BUTTON_DISABLED))
        app->level = (Level)((app->level + 1) % LEVEL_COUNT);
    x += 198;
    if (ui_button(app, (Rectangle){ x, y, 90, h }, "Défis",
                  app->screen == SCREEN_PUZZLE ? BUTTON_ACTIVE : BUTTON_PLAIN))
        app_open_puzzle(app, app->puzzle);
    x += 98;
    if (ui_button(app, (Rectangle){ x, y, 90, h }, "Arène",
                  app->screen == SCREEN_ARENA ? BUTTON_ACTIVE : BUTTON_PLAIN)
        && app->screen != SCREEN_ARENA) app_open_arena(app);

    if (ui_button(app, (Rectangle){ PANEL_RIGHT - 160, y, 160, h }, THEMES[app->theme].name, BUTTON_PLAIN))
        app->theme = (app->theme + 1) % THEME_COUNT;
    if (ui_button(app, (Rectangle){ PANEL_RIGHT - 276, y, 108, h },
                  app->sound_on ? "Son activé" : "Son coupé", BUTTON_PLAIN))
        app->sound_on = !app->sound_on;
}

/* ---------------------------------------------------------------------------
 * Accueil
 * ------------------------------------------------------------------------- */
static void home_mode_row(App *app, float y, const char *title, const char *detail,
                          const char *action, void (*open)(App *))
{
    const Theme *t = theme_of(app);
    ui_card(app, (Rectangle){ PANEL_X, y, PANEL_W, 66 });
    ui_text(app, title, PANEL_X + PAD, y + 10, 23, FONT_BOLD, t->text);
    ui_text(app, detail, PANEL_X + PAD, y + 36, 18, FONT_TEXT, t->muted);
    if (ui_button(app, (Rectangle){ PANEL_RIGHT - 112, y + 14, 98, 38 }, action, BUTTON_PLAIN)) open(app);
}

static void open_two_players(App *app) { app->mode = MODE_TWO_PLAYERS; app_new_game(app); }
static void open_puzzles(App *app)     { app_open_puzzle(app, app->puzzle); }

void panel_draw_home(App *app)
{
    const Theme *t = theme_of(app);
    const float x = PANEL_X;

    ui_text(app, "PENTAGO", x - 3, 48, 82, FONT_BOLD, t->text);
    ui_text(app, "AI", x - 3 + ui_text_width(app, "PENTAGO ", 82, FONT_BOLD), 48, 82, FONT_BOLD, t->accent);
    ui_text(app, "Alignez cinq billes. Méfiez-vous des quarts de tour.", x, 132, 22, FONT_TEXT, t->muted);

    /* Partie contre l'IA : couleur, niveau, puis lancement. */
    const Rectangle r = { x, 178, PANEL_W, 238 };
    ui_card(app, r);
    ui_text(app, "Jouer contre l'IA", x + PAD, r.y + 14, 25, FONT_BOLD, t->text);
    for (int p = 0; p < 2; p++) {
        const Rectangle b = { x + PAD + 221 * (float)p, r.y + 54, 215, 44 };
        if (ui_button(app, b, p == PEARL ? "     Perle, commence" : "     Obsidienne",
                      app->human == (Player)p ? BUTTON_ACTIVE : BUTTON_PLAIN)) app->human = (Player)p;
        small_stone(app, b.x + 24, b.y + 22, 12, (Player)p);
    }
    for (int l = 0; l < LEVEL_COUNT; l++) {
        const Rectangle b = { x + PAD + 110.5f * (float)l, r.y + 110, 104.5f, 40 };
        if (ui_button(app, b, LEVELS[l].name, app->level == (Level)l ? BUTTON_ACTIVE : BUTTON_PLAIN))
            app->level = (Level)l;
    }
    if (ui_button(app, (Rectangle){ x + PAD, r.y + 168, PANEL_W - 2 * PAD, 52 }, "Commencer la partie",
                  BUTTON_PRIMARY)) {
        app->mode = MODE_VS_AI;
        app_new_game(app);
        return;
    }

    home_mode_row(app, 430, "Deux joueurs", "Sur le même écran, chacun son tour", "Jouer", open_two_players);
    home_mode_row(app, 504, "Arène", "MCTS contre Alpha-Bêta, résultats en CSV", "Ouvrir", app_open_arena);
    home_mode_row(app, 578, "Défis tactiques", "Cinq positions, une seule solution chacune", "Résoudre", open_puzzles);

    ui_text(app, "Med Wassim Amira & Mohamed Kallel", x, 668, 20, FONT_BOLD, t->text);
    ui_text(app, "Encadrement : Imen Ben Mansour", x, 692, 18, FONT_TEXT, t->muted);
    if (ui_button(app, (Rectangle){ PANEL_RIGHT - 160, 672, 160, 38 }, THEMES[app->theme].name, BUTTON_PLAIN))
        app->theme = (app->theme + 1) % THEME_COUNT;
}

/* ---------------------------------------------------------------------------
 * Partie en cours
 * ------------------------------------------------------------------------- */
static void draw_game_turn(const App *app)
{
    const GameState *g = &app->game;
    const Player side = g->board.side;
    if (g->result == RESULT_DRAW) {
        const bool twice = has_five(g->board.stones[0]);
        draw_turn_card(app, PANEL_Y, side, "Match nul",
                       twice ? "Les deux couleurs s'alignent en même temps" : "Le plateau est plein", true);
        return;
    }
    if (g->result != RESULT_ONGOING) {
        const Player winner = g->result == RESULT_PEARL ? PEARL : OBSIDIAN;
        draw_turn_card(app, PANEL_Y, winner, TextFormat("%s gagne", PLAYER_NAME[winner]),
                       g->history[g->length - 1].move.skip_rot ? "Cinq alignées dès la pose"
                                                               : "Cinq alignées après la rotation", true);
        return;
    }
    if (!app_human_turn(app))
        draw_turn_card(app, PANEL_Y, side, TextFormat("%s, l'IA réfléchit", PLAYER_NAME[side]),
                       "La fenêtre reste active pendant le calcul", false);
    else if (app->view.choosing_rotation || app->view.anim == ANIM_ROTATE)
        draw_turn_card(app, PANEL_Y, side, TextFormat("%s, phase 2 : pivoter", PLAYER_NAME[side]),
                       "Choisissez une flèche ; clic droit pour reprendre", false);
    else
        draw_turn_card(app, PANEL_Y, side, TextFormat("%s, phase 1 : placer", PLAYER_NAME[side]),
                       "Posez une bille sur une case libre", false);
}

/* Bilan affiché à la place de la télémétrie quand la partie est finie. */
static void draw_game_summary(App *app, float y)
{
    const Theme *t = theme_of(app);
    const GameState *g = &app->game;
    int placed[2] = { 0, 0 }, rotations[2] = { 0, 0 };
    for (int i = 0; i < g->length; i++) {
        placed[g->history[i].before.side]++;
        rotations[g->history[i].move.dir] += !g->history[i].move.skip_rot;
    }
    const Rectangle r = { PANEL_X, y, PANEL_W, 268 };
    ui_card(app, r);
    ui_text(app, "Bilan de la partie", r.x + PAD, y + 12, 22, FONT_BOLD, t->accent);
    draw_metric(app, r.x + PAD,       y + 48, "Tours joués", TextFormat("%d", g->length));
    draw_metric(app, r.x + PAD + 150, y + 48, "Billes Perle", TextFormat("%d", placed[PEARL]));
    draw_metric(app, r.x + PAD + 300, y + 48, "Billes Obsidienne", TextFormat("%d", placed[OBSIDIAN]));
    draw_metric(app, r.x + PAD,       y + 98, "Rotations horaires", TextFormat("%d", rotations[ROT_CW]));
    draw_metric(app, r.x + PAD + 150, y + 98, "Antihoraires", TextFormat("%d", rotations[ROT_CCW]));
    ui_text(app, "Dernier coup", r.x + PAD + 300, y + 98, 16, FONT_TEXT, t->muted);
    draw_move(app, g->history[g->length - 1].move, r.x + PAD + 300, y + 114, 24, t->text);
    ui_text_wrap(app, "L'analyse rejoue chaque position et repère le coup qui a coûté le plus cher.",
                 (Rectangle){ r.x + PAD, y + 154, PANEL_W - 2 * PAD, 40 }, 18, FONT_TEXT, t->muted);
    if (ui_button(app, (Rectangle){ r.x + PAD, y + 206, PANEL_W - 2 * PAD, 46 }, "Analyser et revoir",
                  BUTTON_PRIMARY)) app_start_review(app);
}

static void draw_game_buttons(App *app, float y)
{
    const float w = (PANEL_W - 24) / 4;
    const bool human = app_human_turn(app);
    const bool can_undo = app->view.anim == ANIM_NONE
                       && (app->game.length > 0 || app->view.choosing_rotation);
    if (ui_button(app, (Rectangle){ PANEL_X, y, w, 44 }, "Vision IA",
                  app->vision ? BUTTON_ACTIVE : BUTTON_PLAIN)) app_toggle_vision(app);
    if (ui_button(app, (Rectangle){ PANEL_X + w + 8, y, w, 44 }, "Indice",
                  human ? BUTTON_PLAIN : BUTTON_DISABLED)) app_hint(app);
    if (ui_button(app, (Rectangle){ PANEL_X + 2 * (w + 8), y, w, 44 }, "Annuler",
                  can_undo ? BUTTON_PLAIN : BUTTON_DISABLED)) app_undo(app);
    if (ui_button(app, (Rectangle){ PANEL_X + 3 * (w + 8), y, w, 44 }, "Rejouer",
                  app->game.result != RESULT_ONGOING ? BUTTON_PRIMARY : BUTTON_PLAIN)) app_new_game(app);
}

void panel_draw_game(App *app)
{
    const GameState *g = &app->game;
    float values[CELL_COUNT + 1] = { 0.5f };
    for (int i = 0; i < g->length; i++) values[i + 1] = g->history[i].eval_pearl;

    draw_game_turn(app);
    draw_eval_bar(app, PANEL_Y + 88);
    if (g->result != RESULT_ONGOING && g->length > 0) {
        draw_game_summary(app, PANEL_Y + 144);
    } else {
        /* En dehors de la Vision IA, on montre la dernière réflexion de
         * l'adversaire, jamais une aide que le joueur n'a pas demandée. */
        draw_brain_card(app, PANEL_Y + 144, app->stats_title, app->ai_thinking);
        draw_top_moves(app, PANEL_Y + 296, app->shown_stats.top_count > 0);
    }
    draw_chart(app, (Rectangle){ PANEL_X, PANEL_Y + 420, PANEL_W, 132 }, values, g->length + 1, -1, -1);
    draw_message(app, PANEL_Y + 562);
    draw_game_buttons(app, PANEL_Y + 612);
}

/* ---------------------------------------------------------------------------
 * Revue de partie
 * ------------------------------------------------------------------------- */
void panel_draw_review(App *app)
{
    const Theme *t = theme_of(app);
    const GameState *g = &app->game;
    const int ply = app->review_ply, last = g->length;

    if (ply == 0) {
        draw_turn_card(app, PANEL_Y, PEARL, "Position de départ", "Flèches du clavier pour avancer", false);
    } else {
        const HistoryEntry *h = &g->history[ply - 1];
        char name[48];
        move_to_text(h->move, name, sizeof name);
        draw_turn_card(app, PANEL_Y, h->before.side, name,
                       TextFormat("Coup %d sur %d, joué par %s", ply, last, PLAYER_NAME[h->before.side]),
                       ply - 1 == app->blunder);
    }

    const float w = (PANEL_W - 24) / 4, y = PANEL_Y + 88;
    if (ui_button(app, (Rectangle){ PANEL_X, y, w, 44 }, "Début", ply > 0 ? BUTTON_PLAIN : BUTTON_DISABLED))
        app_review_goto(app, 0);
    if (ui_button(app, (Rectangle){ PANEL_X + w + 8, y, w, 44 }, "Précédent", ply > 0 ? BUTTON_PLAIN : BUTTON_DISABLED))
        app_review_goto(app, ply - 1);
    if (ui_button(app, (Rectangle){ PANEL_X + 2 * (w + 8), y, w, 44 }, "Suivant", ply < last ? BUTTON_PLAIN : BUTTON_DISABLED))
        app_review_goto(app, ply + 1);
    if (ui_button(app, (Rectangle){ PANEL_X + 3 * (w + 8), y, w, 44 }, "Fin", ply < last ? BUTTON_PLAIN : BUTTON_DISABLED))
        app_review_goto(app, last);

    const int known = app->review_done;
    draw_chart(app, (Rectangle){ PANEL_X, PANEL_Y + 146, PANEL_W, 250 }, app->review_eval, known,
               ply, app->blunder >= 0 ? app->blunder + 1 : -1);

    const Rectangle r = { PANEL_X, PANEL_Y + 410, PANEL_W, 148 };
    ui_card(app, r);
    ui_text(app, "Plus grosse erreur", r.x + PAD, r.y + 12, 22, FONT_BOLD, t->accent);
    if (known <= last) {
        ui_text(app, TextFormat("Analyse en cours : %d positions sur %d", known, last + 1),
                r.x + PAD, r.y + 48, 19, FONT_TEXT, t->muted);
    } else if (app->blunder < 0) {
        ui_text(app, "Aucune : les deux camps sont restés solides.", r.x + PAD, r.y + 48, 19, FONT_TEXT, t->text);
    } else {
        const HistoryEntry *h = &g->history[app->blunder];
        char name[48];
        move_to_text(h->move, name, sizeof name);
        ui_text_wrap(app, TextFormat("Coup %d, %s joue %s et perd %d points de chances de gain.",
                                     app->blunder + 1, PLAYER_NAME[h->before.side], name,
                                     (int)lroundf(app->blunder_loss * 100)),
                     (Rectangle){ r.x + PAD, r.y + 42, PANEL_W - 2 * PAD, 40 }, 19, FONT_TEXT, t->text);
        if (ui_button(app, (Rectangle){ r.x + PAD, r.y + 96, 190, 38 }, "Voir ce coup", BUTTON_PLAIN))
            app_review_goto(app, app->blunder + 1);
    }
    if (ui_button(app, (Rectangle){ PANEL_X, PANEL_Y + 612, PANEL_W, 44 }, "Nouvelle partie", BUTTON_PRIMARY))
        app_new_game(app);
}

/* ---------------------------------------------------------------------------
 * Défis tactiques
 * ------------------------------------------------------------------------- */
static void puzzle_hint(App *app)
{
    const Puzzle *p = &PUZZLES[app->puzzle];
    app->puzzle_hints++;
    if (app->puzzle_hints == 1) {
        snprintf(app->message, sizeof app->message, "%s", p->hint);
        return;
    }
    board_cancel_draft(app);
    app->hint_move = p->solution;
    app->hint_cell = p->solution.cell;
    char name[48];
    move_to_text(p->solution, name, sizeof name);
    snprintf(app->message, sizeof app->message, "Solution : %s", name);
}

void panel_draw_puzzle(App *app)
{
    const Theme *t = theme_of(app);
    const Puzzle *p = &PUZZLES[app->puzzle];
    const bool won = app->game.result != RESULT_ONGOING;
    const Rectangle r = { PANEL_X, PANEL_Y, PANEL_W, 188 };

    ui_card(app, r);
    if (won) ui_round_border(r, 12, 2, t->accent);
    ui_text(app, TextFormat("Défi %d sur %d", app->puzzle + 1, PUZZLE_COUNT), r.x + PAD, r.y + 16, 19,
            FONT_TEXT, t->muted);
    ui_text(app, p->title, r.x + PAD, r.y + 38, 34, FONT_BOLD, won ? t->accent : t->text);
    ui_text_wrap(app, p->goal, (Rectangle){ r.x + PAD, r.y + 82, PANEL_W - 2 * PAD, 48 }, 21, FONT_TEXT, t->text);
    small_stone(app, r.x + PAD + 12, r.y + 160, 12, p->side);
    ui_text(app, TextFormat("%s joue et gagne", PLAYER_NAME[p->side]), r.x + PAD + 34, r.y + 149, 20,
            FONT_BOLD, t->text);

    /* Progression : une case par défi, cliquable. */
    const float w = (PANEL_W - 32) / 5;
    for (int i = 0; i < PUZZLE_COUNT; i++) {
        const Rectangle b = { PANEL_X + (float)i * (w + 8), PANEL_Y + 204, w, 44 };
        if (ui_button(app, b, TextFormat(app->solved[i] ? "%d  ok" : "%d", i + 1),
                      i == app->puzzle ? BUTTON_ACTIVE : BUTTON_PLAIN)) { app_open_puzzle(app, i); return; }
    }

    const Rectangle info = { PANEL_X, PANEL_Y + 264, PANEL_W, 150 };
    ui_card(app, info);
    draw_metric(app, info.x + PAD, info.y + 16, "Essais", TextFormat("%d", app->attempts));
    draw_metric(app, info.x + PAD + 150, info.y + 16, "Indices", TextFormat("%d", app->puzzle_hints));
    ui_text_wrap(app, app->message[0] ? app->message
                 : app->view.choosing_rotation ? "Choisissez maintenant le quadrant à pivoter."
                                               : "Posez une bille, puis tournez un quadrant.",
                 (Rectangle){ info.x + PAD, info.y + 76, PANEL_W - 2 * PAD, 60 }, 21,
                 app->message[0] ? FONT_BOLD : FONT_TEXT, won ? t->accent : t->text);

    const float half = (PANEL_W - 8) / 2;
    if (ui_button(app, (Rectangle){ PANEL_X, PANEL_Y + 430, half, 46 },
                  app->puzzle_hints ? "Voir la solution" : "Indice",
                  won || app->puzzle_reset > 0 || app->view.anim != ANIM_NONE ? BUTTON_DISABLED : BUTTON_PLAIN))
        puzzle_hint(app);
    if (ui_button(app, (Rectangle){ PANEL_X + half + 8, PANEL_Y + 430, half, 46 }, "Défi suivant",
                  won ? BUTTON_PRIMARY : BUTTON_PLAIN)) app_open_puzzle(app, app->puzzle + 1);
}

/* ---------------------------------------------------------------------------
 * Arène
 * ------------------------------------------------------------------------- */
static void arena_settings(App *app, float y)
{
    static const int BUDGETS[] = { 50, 100, 200, 400, 1000 };
    static const int GAMES[]   = { 2, 4, 10, 20, 50, 100 };
    const Rectangle r = { PANEL_X, y, PANEL_W, 128 };
    const bool running = app->arena_running;
    const ButtonStyle style = running ? BUTTON_DISABLED : BUTTON_PLAIN;
    ui_card(app, r);

    if (ui_button(app, (Rectangle){ r.x + PAD, y + 16, 134, 40 },
                  TextFormat("%d parties", app->arena_games), style)) {
        int i = 0;
        while (i < 5 && GAMES[i] <= app->arena_games) i++;
        app->arena_games = GAMES[i] > app->arena_games ? GAMES[i] : GAMES[0];
    }
    if (ui_button(app, (Rectangle){ r.x + PAD + 142, y + 16, 134, 40 },
                  TextFormat("%d ms / coup", app->arena_budget), style)) {
        int i = 0;
        while (i < 4 && BUDGETS[i] <= app->arena_budget) i++;
        app->arena_budget = BUDGETS[i] > app->arena_budget ? BUDGETS[i] : BUDGETS[0];
    }
    if (ui_button(app, (Rectangle){ r.x + PAD + 284, y + 16, 152, 40 },
                  app->arena_fast ? "Sans animation" : "Avec animation", BUTTON_PLAIN))
        app->arena_fast = !app->arena_fast;
    if (ui_button(app, (Rectangle){ r.x + PAD, y + 68, PANEL_W - 2 * PAD, 46 },
                  running ? "Arrêter le tournoi" : "Lancer le tournoi",
                  running ? BUTTON_PLAIN : BUTTON_PRIMARY)) {
        if (running) { app_arena_stop(app); board_sync(app, board_empty()); }
        else         app_arena_start(app);
    }
}

static void arena_row(const App *app, float y, const char *label, const char *a, const char *b)
{
    const Theme *t = theme_of(app);
    ui_text(app, label, PANEL_X + PAD, y, 19, FONT_TEXT, t->muted);
    ui_text_right(app, a, PANEL_X + 316, y, 19, FONT_BOLD, t->text);
    ui_text_right(app, b, PANEL_RIGHT - PAD, y, 19, FONT_BOLD, t->text);
}

static void arena_table(const App *app, float y)
{
    const Arena *a = app->arena;
    const Theme *t = theme_of(app);
    const AgentTally *m = &a->tally[0], *ab = &a->tally[1];
    char left[2][24];
    ui_card(app, (Rectangle){ PANEL_X, y, PANEL_W, 190 });
    ui_text(app, "Mesures du tournoi", PANEL_X + PAD, y + 12, 19, FONT_BOLD, t->accent);
    ui_text_right(app, "MCTS", PANEL_X + 316, y + 12, 19, FONT_BOLD, t->accent);
    ui_text_right(app, "Alpha-Bêta", PANEL_RIGHT - PAD, y + 12, 19, FONT_BOLD, t->accent);

    snprintf(left[0], 24, "%.0f ms", tally_ms_per_move(m));
    snprintf(left[1], 24, "%.0f ms", tally_ms_per_move(ab));
    arena_row(app, y + 42, "Temps moyen par coup", left[0], left[1]);
    snprintf(left[0], 24, "%s", human_number(tally_work_per_sec(m)));
    snprintf(left[1], 24, "%s", human_number(tally_work_per_sec(ab)));
    arena_row(app, y + 70, "Simulations ou nœuds / s", left[0], left[1]);
    snprintf(left[0], 24, "%.1f", tally_depth(m));
    snprintf(left[1], 24, "%.1f", tally_depth(ab));
    arena_row(app, y + 98, "Profondeur moyenne", left[0], left[1]);
    snprintf(left[1], 24, "%s", human_number((double)ab->cutoffs));
    arena_row(app, y + 126, "Coupes alpha-bêta", "-", left[1]);
    snprintf(left[1], 24, "%s", human_number((double)ab->tt_hits));
    arena_row(app, y + 154, "Table de transposition utile", "-", left[1]);
}

/* Score en grand, puis une pastille par partie (couleur = vainqueur). */
static void arena_score(const App *app, float y)
{
    const Theme *t = theme_of(app);
    const Arena *a = app->arena;
    const Rectangle r = { PANEL_X, y, PANEL_W, 168 };
    const float cx = r.x + r.width / 2;
    ui_card(app, r);

    ui_text(app, "MCTS", r.x + PAD, y + 20, 26, FONT_BOLD, t->text);
    ui_text_right(app, "Alpha-Bêta", r.x + r.width - PAD, y + 20, 26, FONT_BOLD, t->text);
    ui_text_center(app, TextFormat("%d - %d", a->wins[0], a->wins[1]), cx, y + 36, 46, FONT_BOLD, t->accent);
    const char *status = arena_finished(a)
        ? TextFormat("Tournoi terminé, %d nul%s", a->draws, a->draws > 1 ? "s" : "")
        : TextFormat("Partie %d sur %d, %d nul%s", a->games_done + 1, a->games_total, a->draws,
                     a->draws > 1 ? "s" : "");
    ui_text_center(app, status, cx, y + 76, 19, FONT_TEXT, t->muted);

    if (!arena_finished(a)) {                  /* qui joue quelle couleur ? */
        const int pearl = a->games_done % 2;
        small_stone(app, r.x + PAD + 10, y + 62, 10, pearl == 0 ? PEARL : OBSIDIAN);
        small_stone(app, r.x + r.width - PAD - 10, y + 62, 10, pearl == 1 ? PEARL : OBSIDIAN);
    }

    const int per_row = 25, total = a->games_total;
    const float gap = (r.width - 2 * PAD) / (float)per_row;
    const float size = total <= 50 ? 6 : 4, row_h = total <= 50 ? 20 : 13;
    for (int i = 0; i < total && i < 100; i++) {
        const int in_row = total - i / per_row * per_row < per_row ? total % per_row : per_row;
        const Vector2 c = { cx + ((float)(i % per_row) - (float)(in_row - 1) / 2) * gap,
                            y + 106 + (float)(i / per_row) * row_h };
        if (i >= a->games_done) { DrawRing(c, size - 1.5f, size, 0, 360, 24, t->border); continue; }
        const int w = a->records[i].winner;
        DrawCircleV(c, size, w == 0 ? t->accent : w == 1 ? t->good : t->muted);
    }
    const float ly = y + 143;
    const char *names[3] = { "MCTS", "Alpha-Bêta", "Nul" };
    const Color hues[3] = { t->accent, t->good, t->muted };
    for (int i = 0; i < 3; i++) {
        const float lx = r.x + 110 + 90 * (float)i;
        DrawCircleV((Vector2){ lx, ly + 8 }, 5, hues[i]);
        ui_text(app, names[i], lx + 11, ly, 16, FONT_TEXT, t->muted);
    }
}

void panel_draw_arena(App *app)
{
    const Theme *t = theme_of(app);
    arena_settings(app, PANEL_Y);
    if (!app->arena) {
        const Rectangle r = { PANEL_X, PANEL_Y + 144, PANEL_W, 150 };
        ui_card(app, r);
        ui_text(app, "Comment ça marche ?", r.x + PAD, r.y + 14, 22, FONT_BOLD, t->accent);
        ui_text_wrap(app, "Les deux moteurs disposent du même temps par coup. Chaque ouverture tirée "
                          "au hasard est jouée deux fois, couleurs inversées. À la fin, le détail est "
                          "enregistré dans benchmark_pentago.csv.",
                     (Rectangle){ r.x + PAD, r.y + 46, PANEL_W - 2 * PAD, 100 }, 19, FONT_TEXT, t->text);
        return;
    }
    arena_score(app, PANEL_Y + 142);
    draw_eval_bar(app, PANEL_Y + 324);
    arena_table(app, PANEL_Y + 382);
    if (app->message[0]) draw_message(app, PANEL_Y + 590);
}
