/* ============================================================================
 * ui_board.c — Plateau : géométrie, animations, souris, Vision IA
 * ----------------------------------------------------------------------------
 * Un coup s'anime en trois temps : pose (rebond), courte pause, rotation. Le
 * moteur de règles n'est informé qu'à la fin (app_commit_move), si bien que
 * l'affichage ne peut jamais contredire la partie.
 * ========================================================================== */
#include <math.h>
#include "ui_internal.h"
#include <rlgl.h>              /* après raylib.h, inclus par ui_internal.h */

/* ---------------------------------------------------------------------------
 * Géométrie
 * ------------------------------------------------------------------------- */

/* Position d'un quadrant à l'écran : centre, angle et échelle. */
typedef struct { Vector2 center; float angle, scale; } QuadPose;

static Vector2 quad_center(int q)
{
    const float d = (QUAD_SIZE + QUAD_GAP) / 2;
    return (Vector2){ BOARD_CX + (q % 2 ? d : -d), BOARD_CY + (q / 2 ? d : -d) };
}

/* Case -> écran, en tenant compte de la rotation du quadrant qui la porte. */
static Vector2 cell_in_pose(int cell, QuadPose pose)
{
    const float x = (float)(cell % 6 % 3 - 1) * CELL_PITCH * pose.scale;
    const float y = (float)(cell / 6 % 3 - 1) * CELL_PITCH * pose.scale;
    const float c = cosf(pose.angle * DEG2RAD), s = sinf(pose.angle * DEG2RAD);
    return (Vector2){ pose.center.x + x * c - y * s, pose.center.y + x * s + y * c };
}

Vector2 board_cell_center(int cell)
{
    return cell_in_pose(cell, (QuadPose){ quad_center(cell_quadrant(cell)), 0, 1 });
}

/* Direction (en degrés) du coin extérieur d'un quadrant. */
static float corner_angle(int q)
{
    static const float ANGLES[QUAD_COUNT] = { 225, 315, 135, 45 };
    return ANGLES[q];
}

static float ease_out_back(float t)
{
    const float k = 1.9f, u = t - 1;
    return 1 + (k + 1) * u * u * u + k * u * u;
}

static float ease_in_out_cubic(float t)
{
    return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
}

/* Pose courante d'un quadrant. Pendant la rotation il s'écarte légèrement du
 * centre et rétrécit un peu, pour ne pas mordre sur ses voisins. */
static QuadPose quad_pose(const App *app, int q)
{
    const BoardView *v = &app->view;
    QuadPose p = { quad_center(q), v->tilt[q], 1 - fabsf(v->tilt[q]) * 0.004f };
    if (v->anim != ANIM_ROTATE || v->move.quad != q) return p;

    const float t    = fminf(v->time / TIME_ROTATE, 1);
    const float lift = sinf(PI * t);
    p.angle    = 90 * ease_in_out_cubic(t) * (v->move.dir == ROT_CW ? 1.0f : -1.0f);
    p.scale    = 1 - 0.07f * lift;
    p.center.x += (q % 2 ? 26.0f : -26.0f) * lift;
    p.center.y += (q / 2 ? 26.0f : -26.0f) * lift;
    return p;
}

/* ---------------------------------------------------------------------------
 * Déroulement des coups
 * ------------------------------------------------------------------------- */
void board_sync(App *app, Board b)
{
    BoardView *v = &app->view;
    *v = (BoardView){ .shown = b, .hover_cell = -1, .hover_quad = -1,
                      .last_cell = -1, .last_quad = -1 };
}

void board_begin_move(App *app, Move m, bool rotation_known)
{
    BoardView *v = &app->view;
    v->move           = m;
    v->rotation_known = rotation_known;
    v->anim           = ANIM_PLACE;
    v->time           = 0;
    v->last_cell      = m.cell;
    v->last_quad      = -1;
    v->shown.stones[v->shown.side] |= BIT(m.cell);
    audio_play(app, SOUND_PLACE);
}

void board_begin_rotation(App *app, int quad, int dir)
{
    BoardView *v = &app->view;
    v->choosing_rotation = false;
    v->move.quad = (uint8_t)quad;
    v->move.dir  = (uint8_t)dir;
    v->anim      = ANIM_ROTATE;
    v->time      = 0;
    v->tilt[quad] = 0;
    audio_play(app, SOUND_ROTATE);
}

/* Reprendre la bille posée tant que la rotation n'est pas jouée. */
void board_cancel_draft(App *app)
{
    BoardView *v = &app->view;
    if (!v->choosing_rotation) return;
    v->shown.stones[v->shown.side] &= ~BIT(v->move.cell);
    v->choosing_rotation = false;
    v->last_cell = -1;
}

static void finish_move(App *app)
{
    BoardView *v = &app->view;
    const Move m = v->move;
    v->anim = ANIM_NONE;
    if (!m.skip_rot) {
        for (int p = 0; p < 2; p++)
            v->shown.stones[p] = quad_rotate(v->shown.stones[p], m.quad, m.dir);
        v->last_cell = bitboard_rotate_cell(m.cell, m.quad, m.dir);
        v->last_quad = m.quad;
    }
    v->shown.side = opponent(v->shown.side);
    app_commit_move(app, m);
}

/* Fin de la pose : victoire immédiate, attente du joueur, ou rotation. */
static void after_placement(App *app)
{
    BoardView *v = &app->view;
    v->anim = ANIM_NONE;
    if (has_five(v->shown.stones[v->shown.side])) {
        v->move.skip_rot = 1;
        finish_move(app);
    } else if (v->rotation_known) {
        v->anim = ANIM_PAUSE;
        v->time = 0;
    } else {
        v->choosing_rotation = true;
    }
}

void board_celebrate(App *app, uint64_t cells)
{
    app->view.win_cells = cells;
    app->view.win_time  = app->now;
    if (!cells) return;
    audio_play(app, SOUND_WIN);

    for (int i = 0; i < PARTICLE_COUNT; i++) {
        int skip = GetRandomValue(0, popcount64(cells) - 1);
        uint64_t c = cells;
        while (skip--) c &= c - 1;
        const float angle = (float)GetRandomValue(0, 359) * DEG2RAD;
        const float speed = (float)GetRandomValue(40, 190);
        app->particles[i] = (Particle){
            .pos  = board_cell_center(lowest_bit(c)),
            .vel  = { cosf(angle) * speed, sinf(angle) * speed - 60 },
            .life = (float)GetRandomValue(60, 130) / 100.0f,
            .size = (float)GetRandomValue(15, 38) / 10.0f };
    }
}

void board_update(App *app, float dt)
{
    BoardView *v = &app->view;

    for (int q = 0; q < QUAD_COUNT; q++) {        /* aperçu incliné au survol */
        float target = 0;
        if (v->choosing_rotation && v->hover_quad == q)
            target = v->hover_dir == ROT_CW ? 8.0f : -8.0f;
        v->tilt[q] += (target - v->tilt[q]) * fminf(1, dt * 14);
    }
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        Particle *p = &app->particles[i];
        if (p->life <= 0) continue;
        p->life  -= dt;
        p->vel.y += 190 * dt;
        p->pos.x += p->vel.x * dt;
        p->pos.y += p->vel.y * dt;
    }

    if (v->anim == ANIM_NONE) return;
    v->time += dt;
    if (v->anim == ANIM_PLACE && v->time >= TIME_PLACE) after_placement(app);
    else if (v->anim == ANIM_PAUSE && v->time >= TIME_PAUSE)
        board_begin_rotation(app, v->move.quad, v->move.dir);
    else if (v->anim == ANIM_ROTATE && v->time >= TIME_ROTATE) finish_move(app);
}

/* ---------------------------------------------------------------------------
 * Souris et clavier
 * ------------------------------------------------------------------------- */

/* Rotation visée : flèche extérieure, ou moitié gauche/droite du quadrant. */
static void find_hovered_rotation(App *app)
{
    BoardView *v = &app->view;
    v->hover_quad = -1;
    for (int q = 0; q < QUAD_COUNT; q++) {
        const Vector2 c = quad_center(q);
        const float dx = app->mouse.x - c.x, dy = app->mouse.y - c.y;
        const float half = QUAD_SIZE / 2;
        if (fabsf(dx) <= half && fabsf(dy) <= half) {
            v->hover_quad = q;
            v->hover_dir  = dx >= 0 ? ROT_CW : ROT_CCW;
            return;
        }
        const float dist = sqrtf(dx * dx + dy * dy);
        float gap = atan2f(dy, dx) * RAD2DEG - corner_angle(q);
        while (gap < -180) gap += 360;
        while (gap >  180) gap -= 360;
        if (dist < ARROW_RADIUS + 34 && fabsf(gap) < 60) {
            v->hover_quad = q;
            v->hover_dir  = gap >= 0 ? ROT_CW : ROT_CCW;
            return;
        }
    }
}

static int cell_under_mouse(const App *app)
{
    for (int i = 0; i < CELL_COUNT; i++)
        if (CheckCollisionPointCircle(app->mouse, board_cell_center(i), CELL_PITCH / 2))
            return i;
    return -1;
}

void board_input(App *app)
{
    BoardView *v = &app->view;
    v->hover_cell = v->hover_quad = -1;
    if (v->anim != ANIM_NONE) return;
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    if (!v->choosing_rotation) {                              /* phase 1 */
        const int cell = cell_under_mouse(app);
        const uint64_t taken = v->shown.stones[0] | v->shown.stones[1];
        if (cell < 0 || (taken & BIT(cell))) return;
        v->hover_cell = cell;
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        if (click) board_begin_move(app, (Move){ .cell = (uint8_t)cell }, false);
        return;
    }

    find_hovered_rotation(app);                               /* phase 2 */
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { board_cancel_draft(app); return; }
    if (v->hover_quad >= 0) {
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
        if (click) { board_begin_rotation(app, v->hover_quad, v->hover_dir); return; }
    }
    const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    for (int q = 0; q < QUAD_COUNT; q++) {
        if (IsKeyPressed(KEY_ONE + q)) {
            board_begin_rotation(app, q, shift ? ROT_CCW : ROT_CW);
            return;
        }
    }
}

/* ---------------------------------------------------------------------------
 * Dessin
 * ------------------------------------------------------------------------- */

/* Support 3x3. Les formes sont dessinées dans le repère du quadrant, que
 * rlgl fait tourner pour nous. */
static void draw_tile(const App *app, int q, QuadPose pose)
{
    const Theme *t = theme_of(app);
    const float h = QUAD_SIZE / 2;
    const Rectangle tile = { -h, -h, QUAD_SIZE, QUAD_SIZE };

    rlPushMatrix();
    rlTranslatef(pose.center.x, pose.center.y, 0);
    rlRotatef(pose.angle, 0, 0, 1);
    rlScalef(pose.scale, pose.scale, 1);

    for (int i = 4; i > 0; i--) {                             /* ombre douce */
        const float g = (float)i * 3;
        ui_round_rect((Rectangle){ -h - g, -h - g + 7, QUAD_SIZE + 2 * g, QUAD_SIZE + 2 * g },
                      22 + g, Fade(BLACK, t->shadow * 0.16f));
    }
    ui_round_rect(tile, 22, t->quad_edge);                       /* reflet   */
    ui_round_rect((Rectangle){ -h, -h + 2, QUAD_SIZE, QUAD_SIZE - 2 }, 22, t->quad);
    if (app->view.last_quad == q)
        ui_round_border(tile, 22, 1.5f, Fade(t->accent, 0.55f));

    for (int i = 0; i < 9; i++) {
        const Vector2 c = { (float)(i % 3 - 1) * CELL_PITCH, (float)(i / 3 - 1) * CELL_PITCH };
        DrawCircleSector((Vector2){ c.x, c.y + 1.5f }, STONE_RADIUS + 3, 0, 360, 48, t->quad_edge);
        DrawCircleSector(c, STONE_RADIUS + 3, 0, 360, 48, t->socket);
    }
    rlPopMatrix();
}

/* Vision IA : couleur et pourcentage de chaque case jouable. */
static void draw_heat(const App *app, int cell, Vector2 c)
{
    const Theme *t = theme_of(app);
    const float w = app->heat.winrate[cell];
    if (w < 0) return;

    /* Les écarts utiles sont faibles : on étale l'échelle entre la pire et la
     * meilleure case, avec une amplitude minimale pour ne pas exagérer. */
    float low = 1, high = 0;
    for (int i = 0; i < CELL_COUNT; i++) {
        const float x = app->heat.winrate[i];
        if (x >= 0) { low = fminf(low, x); high = fmaxf(high, x); }
    }
    const float span = fmaxf(high - low, 0.12f);
    const float k = (w - (high - span)) / span;
    const Color hue = k < 0.5f ? ui_mix(t->danger, t->neutral, k * 2)
                               : ui_mix(t->neutral, t->good, k * 2 - 1);
    DrawCircleSector(c, STONE_RADIUS - 1, 0, 360, 40, Fade(hue, 0.30f + 0.35f * fmaxf(k, 0)));
    ui_text_center(app, TextFormat("%d", (int)lroundf(w * 100)), c.x, c.y, 21, FONT_BOLD, t->text);
}

static void draw_stones(App *app, int q, QuadPose pose)
{
    const BoardView *v = &app->view;
    const Theme *t = theme_of(app);
    const bool heat = app->vision && app->heat_ready && app_human_turn(app)
                   && v->anim == ANIM_NONE && !v->choosing_rotation;
    const float pulse = 0.5f + 0.5f * sinf((float)(app->now - v->win_time) * 4.2f);

    for (int cell = 0; cell < CELL_COUNT; cell++) {
        if (cell_quadrant(cell) != q) continue;
        const Vector2 c = cell_in_pose(cell, pose);
        const uint64_t bit = BIT(cell);
        float r = STONE_RADIUS * pose.scale;

        if (!((v->shown.stones[0] | v->shown.stones[1]) & bit)) {
            if (heat) draw_heat(app, cell, c);
            if (v->hover_cell == cell)
                ui_stone(app, c, r, v->shown.side, heat ? 0.75f : 0.45f);
            if (app->hint_cell == cell && !v->choosing_rotation)
                DrawRing(c, r + 1, r + 5, 0, 360, 48,
                         Fade(t->accent, 0.6f + 0.4f * sinf((float)app->now * 5)));
            continue;
        }

        const Player owner = (v->shown.stones[PEARL] & bit) ? PEARL : OBSIDIAN;
        float lift = 0;
        if (v->anim == ANIM_PLACE && cell == v->move.cell) {
            const float k = fminf(v->time / TIME_PLACE, 1);
            r   *= 0.35f + 0.65f * ease_out_back(k);
            lift = 1 - k;
        }
        const bool wins = (v->win_cells & bit) != 0;
        if (wins) DrawRing(c, r - 1, r + 4 + 4 * pulse, 0, 360, 48,
                           Fade(t->accent, 0.45f + 0.5f * pulse));
        ui_soft_shadow((Vector2){ c.x + 2, c.y + 6 + 16 * lift }, r * (1.28f + 0.5f * lift),
                       t->shadow * (1 - 0.4f * lift));
        ui_stone(app, c, r, owner, 1);
        if (v->win_cells && !wins)
            DrawCircleSector(c, r, 0, 360, 40, Fade(t->socket, 0.45f));
        if (cell == v->last_cell && !v->win_cells && v->anim != ANIM_PLACE)
            DrawRing(c, 9, 12, 0, 360, 32, t->mark[owner]);
    }
}

static void draw_labels(const App *app)
{
    const Theme *t = theme_of(app);
    const float edge = QUAD_SIZE + QUAD_GAP / 2 + 16;
    for (int i = 0; i < 6; i++) {
        const Vector2 top = board_cell_center(i), left = board_cell_center(i * 6);
        ui_text_center(app, TextFormat("%c", 'A' + i), top.x, BOARD_CY - edge, 18, FONT_BOLD, t->muted);
        ui_text_center(app, TextFormat("%d", i + 1), BOARD_CX - edge, left.y, 18, FONT_BOLD, t->muted);
    }
}

/* Rotation à recommander pendant la phase 2 : indice demandé ou Vision IA. */
static bool advised_rotation(const App *app, Move *out)
{
    const int cell = app->view.move.cell;
    if (app->hint_cell == cell) { *out = app->hint_move; return true; }
    if (!app->vision || !app->heat_ready || app->heat.winrate[cell] < 0) return false;
    *out = app->heat.best_move[cell];
    return true;
}

static void draw_arrows(const App *app)
{
    const BoardView *v = &app->view;
    const Theme *t = theme_of(app);
    const float glow = 0.5f + 0.5f * sinf((float)app->now * 4);
    Move advice = { 0 };
    const bool advised = advised_rotation(app, &advice);

    for (int q = 0; q < QUAD_COUNT; q++) {
        for (int dir = ROT_CW; dir <= ROT_CCW; dir++) {
            const float sign = dir == ROT_CW ? 1.0f : -1.0f;
            const float from = corner_angle(q) + sign * 13, to = corner_angle(q) + sign * 37;
            const bool hover = v->hover_quad == q && v->hover_dir == dir;
            const bool best  = advised && advice.quad == q && advice.dir == dir;
            const Color color = best ? t->good : t->accent;

            ui_arc_arrow(quad_center(q), ARROW_RADIUS, from, to, hover ? 20 : 14,
                         Fade(color, hover ? 0.28f : 0.07f + 0.10f * glow));   /* halo */
            ui_arc_arrow(quad_center(q), ARROW_RADIUS, from, to, hover ? 8 : 6,
                         Fade(color, hover || best ? 1.0f : 0.75f));
        }
    }
}

void board_draw(App *app)
{
    const BoardView *v = &app->view;
    if (v->choosing_rotation) draw_arrows(app);
    else                      draw_labels(app);

    /* Le quadrant en mouvement se dessine en dernier, au-dessus des autres. */
    const int moving = v->anim == ANIM_ROTATE ? v->move.quad : -1;
    for (int pass = 0; pass < 2; pass++) {
        for (int q = 0; q < QUAD_COUNT; q++) {
            if ((q == moving) != (pass == 1)) continue;
            const QuadPose pose = quad_pose(app, q);
            draw_tile(app, q, pose);
            draw_stones(app, q, pose);
        }
    }
    for (int i = 0; i < PARTICLE_COUNT; i++) {
        const Particle *p = &app->particles[i];
        if (p->life > 0)
            DrawCircleV(p->pos, p->size, Fade(theme_of(app)->accent, fminf(1, p->life * 1.6f)));
    }
}
