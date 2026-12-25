/* ============================================================================
 * ui.c — Contrôleur de l'interface
 * ----------------------------------------------------------------------------
 * Boucle : lire les entrées -> faire avancer l'IA d'une tranche -> dessiner.
 * L'IA ne dispose que de quelques millisecondes par image (THINK_SLICE_MS) :
 * la fenêtre reste fluide et la télémétrie évolue en direct, sans thread.
 * ========================================================================== */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "ui_internal.h"

#define THINK_SLICE_MS    11.0        /* sur 16,7 ms disponibles à 60 Hz     */
#define ANALYST_NODES     1200000
#define ANALYST_SHORT_MS  500.0       /* barre d'évaluation seule            */
#define ANALYST_LONG_MS   4000.0      /* Vision IA activée                   */
#define REVIEW_MS         160.0       /* par position, en revue de partie    */
#define HINT_MIN_MS       350.0

static const MctsConfig ANALYST = { .budget_ms = ANALYST_SHORT_MS,
                                    .exploration = 0.4f, .use_heuristic = true };

const Theme *theme_of(const App *app) { return &THEMES[app->theme]; }

static float to_pearl(float winrate, Player side)
{
    return side == PEARL ? winrate : 1 - winrate;
}

static float result_eval(Result r)
{
    return r == RESULT_PEARL ? 1.0f : r == RESULT_OBSIDIAN ? 0.0f : 0.5f;
}

/* ---------------------------------------------------------------------------
 * Partie
 * ------------------------------------------------------------------------- */
bool app_human_turn(const App *app)
{
    if (app->screen == SCREEN_PUZZLE) return app->game.result == RESULT_ONGOING;
    if (app->screen != SCREEN_GAME || app->game.result != RESULT_ONGOING) return false;
    return app->mode == MODE_TWO_PLAYERS || app->game.board.side == app->human;
}

/* Oublie toute analyse en cours : à appeler dès que la position change. */
static void reset_thinking(App *app)
{
    app->ai_thinking = app->analyst_busy = app->heat_ready = false;
    app->hint_cell = -1;
}

static void load_position(App *app, Board b)
{
    reset_thinking(app);
    game_reset(&app->game, b);
    board_sync(app, b);
}

void app_go_home(App *app)
{
    app->screen = SCREEN_HOME;
    app->arena_running = false;
    load_position(app, board_empty());
}

/* L'IA est recréée quand le niveau change (le moteur peut être différent). */
static bool prepare_ai(App *app)
{
    if (app->ai_created && app->ai.cfg.name == LEVELS[app->level].name) return true;
    if (app->ai_created) agent_destroy(&app->ai);
    app->ai_created = agent_create(&app->ai, LEVELS[app->level], (uint64_t)time(NULL));
    return app->ai_created;
}

void app_new_game(App *app)
{
    app->screen = SCREEN_GAME;
    app->arena_running = false;
    app->shown_stats = (AIStats){ .winrate = 0.5f };
    app->eval_target = 0.5f;
    app->message[0]  = '\0';
    load_position(app, board_empty());
}

/* Annule jusqu'à rendre la main à l'humain : 1 coup à deux, 2 contre l'IA. */
void app_undo(App *app)
{
    if (app->view.anim != ANIM_NONE) return;
    if (app->view.choosing_rotation) { board_cancel_draft(app); return; }
    if (!game_undo(&app->game)) return;
    while (app->mode == MODE_VS_AI && app->game.length > 0
           && app->game.board.side != app->human) game_undo(&app->game);

    const int n = app->game.length;
    reset_thinking(app);
    board_sync(app, app->game.board);
    app->eval_target = n ? app->game.history[n - 1].eval_pearl : 0.5f;
    snprintf(app->message, sizeof app->message, "Coup annulé.");
}

static void commit_game_move(App *app, Move m)
{
    const Player mover = app->game.board.side;
    const bool human = app_human_turn(app);
    float w = human ? -1 : app->ai.stats.winrate;
    if (human && app->analyst_busy) w = mcts_move_winrate(&app->analyst, m);
    float eval = w < 0 ? app->eval_target : to_pearl(w, mover);

    const Board after = rules_apply(app->game.board, m);
    const Result r = rules_result(&after);
    if (r != RESULT_ONGOING) eval = result_eval(r);
    game_play(&app->game, m, eval);
    app->eval_target = eval;
    app->message[0]  = '\0';
    reset_thinking(app);

    if (r != RESULT_ONGOING) {
        uint64_t cells = bitboard_five_cells(after.stones[0]) | bitboard_five_cells(after.stones[1]);
        board_celebrate(app, cells);
    }
}

/* ---------------------------------------------------------------------------
 * Analyste : évaluation permanente, Vision IA, indice
 * ------------------------------------------------------------------------- */
static void run_analyst(App *app)
{
    if (!app->analyst_ok) return;
    if (!app->analyst_busy) {
        mcts_begin(&app->analyst, &app->game.board, ANALYST);
        app->analyst_busy = true;
        app->heat_time = 0;
    }
    if (app->vision) mcts_extend(&app->analyst, ANALYST_LONG_MS);
    mcts_step(&app->analyst, THINK_SLICE_MS);

    const AIStats *s = &app->analyst.stats;
    if (app->analyst.spent_ms > 80)
        app->eval_target = to_pearl(s->winrate, app->game.board.side);
    if (app->vision && app->now - app->heat_time > 0.15) {
        mcts_heatmap(&app->analyst, &app->heat);
        app->heat_ready = true;
        app->heat_time  = app->now;
    }
    /* Sans Vision IA, le panneau garde la dernière réflexion de l'adversaire ;
     * l'analyste n'y montre ses mesures que s'il n'y a rien d'autre à voir. */
    if (app->vision || app->mode == MODE_TWO_PLAYERS || app->game.length == 0) {
        app->shown_stats = *s;
        if (!app->vision) app->shown_stats.top_count = 0;
        snprintf(app->stats_title, sizeof app->stats_title, "Analyste MCTS");
    }
}

void app_toggle_vision(App *app)
{
    app->vision = !app->vision;
    app->heat_ready = false;
    app->heat_time  = 0;
}

void app_hint(App *app)
{
    if (!app_human_turn(app) || app->view.anim != ANIM_NONE || !app->analyst_ok) return;
    board_cancel_draft(app);
    run_analyst(app);
    if (app->analyst.spent_ms < HINT_MIN_MS) {
        /* Le joueur a cliqué très tôt : on termine l'analyse tout de suite. */
        mcts_step(&app->analyst, HINT_MIN_MS - app->analyst.spent_ms);
    }
    app->hint_move = mcts_best_move(&app->analyst);
    app->hint_cell = app->hint_move.cell;

    char name[48], why[160];
    move_to_text(app->hint_move, name, sizeof name);
    agent_explain(&app->game.board, app->hint_move, why, sizeof why);
    snprintf(app->message, sizeof app->message, "%s : %s", name, why);
}

static void update_game(App *app)
{
    if (app->game.result != RESULT_ONGOING) return;
    if (app_human_turn(app)) {
        if (app->view.anim == ANIM_NONE) run_analyst(app);
        board_input(app);
        return;
    }
    if (app->view.anim != ANIM_NONE || !prepare_ai(app)) return;

    if (!app->ai_thinking) {
        agent_begin(&app->ai, &app->game.board);
        app->ai_thinking = true;
        snprintf(app->stats_title, sizeof app->stats_title, "Niveau %s", app->ai.cfg.name);
    }
    const bool ready = agent_step(&app->ai, THINK_SLICE_MS);
    app->shown_stats = app->ai.stats;
    if (app->ai.cfg.engine != ENGINE_RANDOM)
        app->eval_target = to_pearl(app->ai.stats.winrate, app->game.board.side);
    if (ready) board_begin_move(app, app->ai.best, true);
}

/* ---------------------------------------------------------------------------
 * Revue de partie
 * ------------------------------------------------------------------------- */
void app_review_goto(App *app, int ply)
{
    const GameState *g = &app->game;
    if (ply < 0 || ply > g->length) return;
    app->review_ply = ply;
    const Board b = ply == g->length ? g->board : g->history[ply].before;
    board_sync(app, b);
    if (ply > 0) {
        const Move m = g->history[ply - 1].move;
        app->view.last_cell = m.skip_rot ? m.cell : bitboard_rotate_cell(m.cell, m.quad, m.dir);
        app->view.last_quad = m.skip_rot ? -1 : m.quad;
    }
    if (ply == g->length)
        app->view.win_cells = bitboard_five_cells(b.stones[0]) | bitboard_five_cells(b.stones[1]);
}

void app_start_review(App *app)
{
    app->screen = SCREEN_REVIEW;
    app->review_done = 0;
    app->blunder = -1;
    app->analyst_busy = false;
    app_review_goto(app, app->game.length);
}

/* Plus grosse erreur = coup qui a le plus réduit les chances de son auteur. */
static void find_blunder(App *app)
{
    app->blunder = -1;
    app->blunder_loss = 0.10f;                    /* en dessous : du bruit */
    for (int i = 0; i < app->game.length; i++) {
        const Player mover = app->game.history[i].before.side;
        const float loss = to_pearl(app->review_eval[i], mover)
                         - to_pearl(app->review_eval[i + 1], mover);
        if (loss > app->blunder_loss) { app->blunder_loss = loss; app->blunder = i; }
    }
}

/* Réévalue toutes les positions avec le même analyste et le même budget : la
 * courbe est cohérente, contrairement aux estimations faites en jouant. */
static void update_review(App *app)
{
    const GameState *g = &app->game;
    if (IsKeyPressed(KEY_LEFT)  || IsKeyPressedRepeat(KEY_LEFT))  app_review_goto(app, app->review_ply - 1);
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT)) app_review_goto(app, app->review_ply + 1);
    if (app->review_done > g->length || !app->analyst_ok) return;

    const int i = app->review_done;
    if (i == g->length && g->result != RESULT_ONGOING) {
        app->review_eval[i] = result_eval(g->result);
        app->review_done++;
        find_blunder(app);
        return;
    }
    const Board b = i == g->length ? g->board : g->history[i].before;
    if (!app->analyst_busy) {
        MctsConfig cfg = ANALYST;
        cfg.budget_ms = REVIEW_MS;
        mcts_begin(&app->analyst, &b, cfg);
        app->analyst_busy = true;
    }
    if (!mcts_step(&app->analyst, THINK_SLICE_MS)) return;
    app->review_eval[i] = to_pearl(app->analyst.stats.winrate, b.side);
    app->analyst_busy = false;
    app->review_done++;
    if (app->review_done > g->length) find_blunder(app);
}

/* ---------------------------------------------------------------------------
 * Défis
 * ------------------------------------------------------------------------- */
void app_open_puzzle(App *app, int index)
{
    app->screen = SCREEN_PUZZLE;
    app->arena_running = false;
    app->puzzle = (index + PUZZLE_COUNT) % PUZZLE_COUNT;
    app->attempts = app->puzzle_hints = 0;
    app->puzzle_reset = 0;
    app->vision = false;
    app->message[0] = '\0';
    load_position(app, puzzle_board(&PUZZLES[app->puzzle]));
}

static void commit_puzzle_move(App *app, Move m)
{
    const Puzzle *p = &PUZZLES[app->puzzle];
    const Board after = rules_apply(app->game.board, m);
    app->attempts++;
    if (puzzle_is_solved_by(p, m)) {
        app->solved[app->puzzle] = true;
        game_play(&app->game, m, 0.5f);
        reset_thinking(app);
        board_celebrate(app, bitboard_five_cells(after.stones[p->side]));
        snprintf(app->message, sizeof app->message, "Résolu en %d essai%s !",
                 app->attempts, app->attempts > 1 ? "s" : "");
        return;
    }
    const Result r = rules_result(&after);
    snprintf(app->message, sizeof app->message, "%s",
             r == RESULT_DRAW ? "Double alignement : ce n'est qu'un nul. Réessayez."
             : r != RESULT_ONGOING ? "Ce coup fait gagner l'adversaire ! Réessayez."
             : "Pas encore. La position est remise en place.");
    app->puzzle_reset = app->now + 1.1;          /* laisser voir le résultat */
}

static void update_puzzle(App *app)
{
    if (app->puzzle_reset > 0) {
        if (app->now < app->puzzle_reset) return;
        app->puzzle_reset = 0;
        load_position(app, puzzle_board(&PUZZLES[app->puzzle]));
    }
    if (app_human_turn(app)) board_input(app);
}

/* ---------------------------------------------------------------------------
 * Arène
 * ------------------------------------------------------------------------- */
void app_open_arena(App *app)
{
    app->screen = SCREEN_ARENA;
    app->message[0] = '\0';
    load_position(app, board_empty());
}

void app_arena_stop(App *app)
{
    if (app->arena) { arena_destroy(app->arena); free(app->arena); app->arena = NULL; }
    app->arena_running = false;
}

void app_arena_start(App *app)
{
    app_arena_stop(app);
    app->arena = malloc(sizeof *app->arena);
    if (!app->arena || !arena_create(app->arena, arena_mcts_config(app->arena_budget),
                                     arena_alphabeta_config(app->arena_budget),
                                     app->arena_games, (uint64_t)time(NULL))) {
        free(app->arena);
        app->arena = NULL;
        snprintf(app->message, sizeof app->message, "Mémoire insuffisante.");
        return;
    }
    app->arena_running = true;
    app->arena_saved   = false;
    app->arena_hold    = 0;
    app->message[0]    = '\0';
    app->eval_target   = 0.5f;
    board_sync(app, app->arena->game.board);
}

static void commit_arena_move(App *app, Move m)
{
    Arena *a = app->arena;
    const Board after = rules_apply(a->game.board, m);
    const bool over = arena_commit(a, m);
    if (!over) return;

    board_celebrate(app, bitboard_five_cells(after.stones[0]) | bitboard_five_cells(after.stones[1]));
    app->arena_hold = app->now + (app->arena_fast ? 0.35 : 1.8);
    if (!arena_finished(a)) return;
    app->arena_running = false;
    app->arena_saved   = arena_write_csv(a, ARENA_CSV_FILE);
    snprintf(app->message, sizeof app->message, "%s %s",
             app->arena_saved ? "Résultats exportés dans" : "Impossible d'écrire", ARENA_CSV_FILE);
}

static void update_arena(App *app)
{
    if (!app->arena_running || app->view.anim != ANIM_NONE) return;
    if (app->arena_hold > 0) {                    /* savourer la fin de partie */
        if (app->now < app->arena_hold) return;
        app->arena_hold = 0;
        board_sync(app, app->arena->game.board);
    }
    Arena *a = app->arena;
    const int who = arena_current_agent(a);
    Move m;
    const bool ready = arena_think(a, THINK_SLICE_MS, &m);
    app->shown_stats = a->agents[who].stats;
    app->eval_target = to_pearl(app->shown_stats.winrate, a->game.board.side);
    if (!ready) return;
    if (!app->arena_fast) { board_begin_move(app, m, true); return; }

    /* Mode rapide : aucun délai d'animation, le coup est joué directement. */
    board_sync(app, rules_apply(a->game.board, m));
    app->view.last_cell = m.skip_rot ? m.cell : bitboard_rotate_cell(m.cell, m.quad, m.dir);
    commit_arena_move(app, m);
}

/* ---------------------------------------------------------------------------
 * Aiguillage
 * ------------------------------------------------------------------------- */
void app_commit_move(App *app, Move m)
{
    switch (app->screen) {
    case SCREEN_GAME:   commit_game_move(app, m);   break;
    case SCREEN_PUZZLE: commit_puzzle_move(app, m); break;
    case SCREEN_ARENA:  if (app->arena_running) commit_arena_move(app, m); break;
    case SCREEN_HOME:   game_play(&app->game, m, 0.5f); break;
    case SCREEN_REVIEW: break;
    }
}

/* Accueil : une partie de démonstration se joue toute seule en fond. */
static void update_home(App *app)
{
    static double next_move;
    if (app->view.anim != ANIM_NONE || app->now < next_move) return;
    if (app->game.result != RESULT_ONGOING || app->game.length > 22) {
        load_position(app, board_empty());
    } else {
        Move moves[MAX_MOVES];
        const int n = rules_generate(&app->game.board, moves, true);
        board_begin_move(app, moves[GetRandomValue(0, n - 1)], true);
    }
    next_move = app->now + 1.5;
}

static void update_shortcuts(App *app)
{
    if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
    if (IsKeyPressed(KEY_T))   app->theme = (app->theme + 1) % THEME_COUNT;
    if (IsKeyPressed(KEY_S))   app->sound_on = !app->sound_on;
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (app->view.choosing_rotation) board_cancel_draft(app);
        else if (app->screen != SCREEN_HOME) app_go_home(app);
    }
    if (app->screen != SCREEN_GAME) return;
    if (IsKeyPressed(KEY_V)) app_toggle_vision(app);
    if (IsKeyPressed(KEY_H)) app_hint(app);
    if (IsKeyPressed(KEY_U)) app_undo(app);
    if (IsKeyPressed(KEY_N)) app_new_game(app);
}

static void update(App *app, float dt)
{
    /* Le repère virtuel est centré et agrandi au maximum dans la fenêtre. */
    const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    app->camera.zoom   = fmaxf(0.2f, fminf(sw / UI_WIDTH, sh / UI_HEIGHT));
    app->camera.target = (Vector2){ UI_WIDTH / 2, UI_HEIGHT / 2 };
    app->camera.offset = (Vector2){ sw / 2, sh / 2 };
    app->mouse = GetScreenToWorld2D(GetMousePosition(), app->camera);
    app->now   = GetTime();

    SetMouseCursor(MOUSE_CURSOR_DEFAULT);
    update_shortcuts(app);
    board_update(app, dt);
    switch (app->screen) {
    case SCREEN_HOME:   update_home(app);   break;
    case SCREEN_GAME:   update_game(app);   break;
    case SCREEN_REVIEW: update_review(app); break;
    case SCREEN_PUZZLE: update_puzzle(app); break;
    case SCREEN_ARENA:  update_arena(app);  break;
    }
    app->eval_shown += (app->eval_target - app->eval_shown) * fminf(1, dt * 6);
}

static void draw(App *app)
{
    BeginDrawing();
    ClearBackground(theme_of(app)->background);
    BeginMode2D(app->camera);
    board_draw(app);
    if (app->screen != SCREEN_HOME) panel_draw_header(app);
    switch (app->screen) {
    case SCREEN_HOME:   panel_draw_home(app);   break;
    case SCREEN_GAME:   panel_draw_game(app);   break;
    case SCREEN_REVIEW: panel_draw_review(app); break;
    case SCREEN_PUZZLE: panel_draw_puzzle(app); break;
    case SCREEN_ARENA:  panel_draw_arena(app);  break;
    }
    EndMode2D();
    EndDrawing();
}

int ui_run(void)
{
    static App app = { .sound_on = true, .level = LEVEL_STRATEGIST, .human = PEARL,
                       .eval_target = 0.5f, .eval_shown = 0.5f, .blunder = -1,
                       .arena_games = 10, .arena_budget = 200 };

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow((int)UI_WIDTH, (int)UI_HEIGHT, "PENTAGO AI");
    if (!IsWindowReady()) return 1;
    SetWindowMinSize(900, 535);
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);
    draw_init();
    audio_init();
    app.analyst_ok = mcts_create(&app.analyst, ANALYST_NODES, (uint64_t)time(NULL));
    app_go_home(&app);

    while (!WindowShouldClose() && !app.quit) {
        update(&app, fminf(GetFrameTime(), 0.05f));
        draw(&app);
    }

    app_arena_stop(&app);
    if (app.ai_created) agent_destroy(&app.ai);
    mcts_destroy(&app.analyst);
    audio_shutdown();
    draw_shutdown();
    CloseWindow();
    return 0;
}
