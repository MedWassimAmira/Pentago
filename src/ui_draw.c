/* ============================================================================
 * ui_draw.c — Primitives de dessin
 * ----------------------------------------------------------------------------
 * Billes : sphères éclairées calculées pixel par pixel au démarrage.
 * Textes : la police est rastérisée à la taille exacte de l'écran, elle reste
 *          donc nette quelle que soit la taille de la fenêtre.
 * ========================================================================== */
#include <math.h>
#include <string.h>
#include "font_data.h"
#include "ui_internal.h"
#include <rlgl.h>              /* après raylib.h, inclus par ui_internal.h */

#define STONE_PIXELS 192
#define FONT_SLOTS   40

typedef struct { int px; FontId id; Font font; } FontSlot;

static Texture2D g_stones[THEME_COUNT][2], g_shadow;
static FontSlot  g_fonts[FONT_SLOTS];
static int       g_font_count;

/* ---------------------------------------------------------------------------
 * Textures procédurales
 * ------------------------------------------------------------------------- */
static unsigned char to_byte(float v)
{
    return (unsigned char)(fmaxf(0.0f, fminf(1.0f, v)) * 255.0f);
}

/* Éclaire une sphère : diffusion + reflet spéculaire + liseré de contour. */
static Texture2D make_stone(Color base)
{
    Image img = GenImageColor(STONE_PIXELS, STONE_PIXELS, BLANK);
    const float half = STONE_PIXELS / 2.0f;
    const float lx = -0.42f, ly = -0.60f, lz = 0.68f;       /* lumière */

    for (int y = 0; y < STONE_PIXELS; y++) {
        for (int x = 0; x < STONE_PIXELS; x++) {
            const float nx = ((float)x + 0.5f - half) / (half - 2.0f);
            const float ny = ((float)y + 0.5f - half) / (half - 2.0f);
            const float r2 = nx * nx + ny * ny;
            const float edge = (1.0f - sqrtf(r2)) * (half - 2.0f);
            if (edge < -1.0f) continue;

            const float nz = sqrtf(fmaxf(0.0f, 1.0f - r2));
            const float diffuse  = fmaxf(0.0f, nx * lx + ny * ly + nz * lz);
            const float mirror   = fmaxf(0.0f, 2.0f * diffuse * nz - lz);
            const float specular = 0.75f * powf(mirror, 42.0f) + 0.10f * powf(mirror, 6.0f);
            const float light    = 0.34f + 0.74f * diffuse;
            const float rim      = 0.16f * powf(1.0f - nz, 3.0f);
            ImageDrawPixel(&img, x, y, (Color){
                to_byte((float)base.r / 255.0f * light + specular + rim),
                to_byte((float)base.g / 255.0f * light + specular + rim),
                to_byte((float)base.b / 255.0f * light + specular + rim),
                to_byte(edge + 0.5f) });
        }
    }
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
    return tex;
}

static Texture2D make_shadow(void)
{
    enum { N = 128 };
    Image img = GenImageColor(N, N, BLANK);
    for (int y = 0; y < N; y++) {
        for (int x = 0; x < N; x++) {
            const float dx = ((float)x + 0.5f) / (N / 2.0f) - 1.0f;
            const float dy = ((float)y + 0.5f) / (N / 2.0f) - 1.0f;
            const float fall = fmaxf(0.0f, 1.0f - sqrtf(dx * dx + dy * dy));
            ImageDrawPixel(&img, x, y, (Color){ 0, 0, 0, to_byte(fall * fall * (3 - 2 * fall)) });
        }
    }
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
    return tex;
}

void draw_init(void)
{
    for (int t = 0; t < THEME_COUNT; t++)
        for (int p = 0; p < 2; p++) g_stones[t][p] = make_stone(THEMES[t].stone[p]);
    g_shadow = make_shadow();
}

static void unload_fonts(void)
{
    for (int i = 0; i < g_font_count; i++) UnloadFont(g_fonts[i].font);
    g_font_count = 0;
}

void draw_shutdown(void)
{
    for (int t = 0; t < THEME_COUNT; t++)
        for (int p = 0; p < 2; p++) UnloadTexture(g_stones[t][p]);
    UnloadTexture(g_shadow);
    unload_fonts();
}

static void draw_sprite(Texture2D tex, Vector2 c, float radius, Color tint)
{
    const Rectangle src = { 0, 0, (float)tex.width, (float)tex.height };
    const Rectangle dst = { c.x - radius, c.y - radius, 2 * radius, 2 * radius };
    DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0, tint);
}

void ui_stone(const App *app, Vector2 c, float radius, Player p, float alpha)
{
    draw_sprite(g_stones[app->theme][p], c, radius, Fade(WHITE, alpha));
}

void ui_soft_shadow(Vector2 c, float radius, float alpha)
{
    draw_sprite(g_shadow, c, radius, Fade(WHITE, alpha));
}

Color ui_mix(Color a, Color b, float t)
{
    t = fmaxf(0.0f, fminf(1.0f, t));
    return (Color){ (unsigned char)((float)a.r + ((float)b.r - (float)a.r) * t),
                    (unsigned char)((float)a.g + ((float)b.g - (float)a.g) * t),
                    (unsigned char)((float)a.b + ((float)b.b - (float)a.b) * t),
                    (unsigned char)((float)a.a + ((float)b.a - (float)a.a) * t) };
}

/* ---------------------------------------------------------------------------
 * Textes
 * ------------------------------------------------------------------------- */

/* Police à la taille demandée en pixels réels, chargée au premier usage. */
static Font font_for(const App *app, float size, FontId id)
{
    const int px = (int)lroundf(size * app->camera.zoom);
    for (int i = 0; i < g_font_count; i++)
        if (g_fonts[i].px == px && g_fonts[i].id == id) return g_fonts[i].font;

    /* Cache plein (fenêtre redimensionnée) : tout vider, après avoir envoyé
     * au GPU les textes déjà en attente qui utilisent ces textures. */
    if (g_font_count == FONT_SLOTS) { rlDrawRenderBatchActive(); unload_fonts(); }

    int codepoints[256], n = 0;
    for (int c = 0x20; c <= 0x7E; c++) codepoints[n++] = c;
    for (int c = 0xA0; c <= 0xFF; c++) codepoints[n++] = c;
    static const int EXTRA[] = { 0x152, 0x153, 0x2013, 0x2014, 0x2019, 0x2026 };
    for (size_t i = 0; i < sizeof EXTRA / sizeof EXTRA[0]; i++) codepoints[n++] = EXTRA[i];

    const unsigned char *data = id == FONT_BOLD ? FONT_SEMIBOLD : FONT_MEDIUM;
    const int length = id == FONT_BOLD ? (int)sizeof FONT_SEMIBOLD : (int)sizeof FONT_MEDIUM;
    Font f = LoadFontFromMemory(".ttf", data, length, px, codepoints, n);
    SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    g_fonts[g_font_count++] = (FontSlot){ px, id, f };
    return f;
}

float ui_text_width(const App *app, const char *s, float size, FontId font)
{
    return MeasureTextEx(font_for(app, size, font), s, size, 0).x;
}

void ui_text(const App *app, const char *s, float x, float y, float size,
             FontId font, Color color)
{
    /* On aligne le texte sur la grille des pixels réels : pas de flou. */
    const float z = app->camera.zoom;
    const Vector2 pos = { roundf(x * z) / z, roundf(y * z) / z };
    DrawTextEx(font_for(app, size, font), s, pos, size, 0, color);
}

void ui_text_center(const App *app, const char *s, float cx, float cy, float size,
                    FontId font, Color color)
{
    ui_text(app, s, cx - ui_text_width(app, s, size, font) / 2, cy - size / 2,
            size, font, color);
}

void ui_text_right(const App *app, const char *s, float right, float y, float size,
                   FontId font, Color color)
{
    ui_text(app, s, right - ui_text_width(app, s, size, font), y, size, font, color);
}

/* Retour à la ligne automatique : on ajoute les mots un à un, et on revient
 * au dernier espace dès que la ligne devient trop large. */
float ui_text_wrap(const App *app, const char *s, Rectangle box, float size,
                   FontId font, Color color)
{
    char  line[256];
    float y = box.y;
    while (*s) {
        size_t fit = 0, end = 0;
        while (s[end] && end < sizeof line - 1) {
            end += strcspn(s + end + 1, " ") + 1;          /* mot suivant */
            if (end >= sizeof line) break;
            memcpy(line, s, end);
            line[end] = '\0';
            if (fit && ui_text_width(app, line, size, font) > box.width) break;
            fit = end;
        }
        if (!fit) break;                    /* mot démesuré : on renonce */
        memcpy(line, s, fit);
        line[fit] = '\0';
        ui_text(app, line, box.x, y, size, font, color);
        y += size * 1.12f;
        s += fit;
        while (*s == ' ') s++;
    }
    return y - box.y;
}

/* ---------------------------------------------------------------------------
 * Cartes, boutons, flèches
 * ------------------------------------------------------------------------- */
void ui_round_rect(Rectangle r, float radius, Color fill)
{
    DrawRectangleRounded(r, 2 * radius / fminf(r.width, r.height), 10, fill);
}

void ui_round_border(Rectangle r, float radius, float thick, Color color)
{
    /* Raylib trace vers l'extérieur : on rentre le cadre d'une épaisseur. */
    const Rectangle in = { r.x + thick, r.y + thick, r.width - 2 * thick, r.height - 2 * thick };
    DrawRectangleRoundedLinesEx(in, 2 * radius / fminf(in.width, in.height), 10, thick, color);
}

void ui_card(const App *app, Rectangle r)
{
    ui_round_rect(r, 12, theme_of(app)->card);
    ui_round_border(r, 12, 1, theme_of(app)->border);
}

/* Bouton en mode immédiat : il se dessine et renvoie true s'il est cliqué. */
bool ui_button(App *app, Rectangle r, const char *label, ButtonStyle style)
{
    const Theme *t = theme_of(app);
    const bool enabled = style != BUTTON_DISABLED;
    const bool hover   = enabled && CheckCollisionPointRec(app->mouse, r);
    const bool pressed = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    Color fill = t->card, ink = t->text, line = t->border;

    if (style == BUTTON_PRIMARY)  { fill = t->accent; ink = t->on_accent; line = t->accent; }
    if (style == BUTTON_ACTIVE)   { fill = ui_mix(t->card, t->accent, 0.18f); line = t->accent; }
    if (style == BUTTON_DISABLED) ink = Fade(t->muted, 0.5f);
    if (hover) {
        fill = ui_mix(fill, t->text, 0.08f);
        if (style == BUTTON_PLAIN) line = t->muted;
        SetMouseCursor(MOUSE_CURSOR_POINTING_HAND);
    }
    if (pressed) r.y += 1;

    ui_round_rect(r, 8, fill);
    ui_round_border(r, 8, 1, line);
    const float size = r.height >= 44 ? 21.0f : 18.0f;
    ui_text_center(app, label, r.x + r.width / 2, r.y + r.height / 2, size, FONT_BOLD, ink);

    const bool clicked = hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (clicked) audio_play(app, SOUND_TICK);
    return clicked;
}

/* Arc fléché allant de l'angle `from` à l'angle `to` (degrés, sens horaire
 * positif car l'axe y de l'écran descend). */
void ui_arc_arrow(Vector2 c, float radius, float from, float to, float thick, Color color)
{
    const float sign = to > from ? 1.0f : -1.0f;
    DrawRing(c, radius - thick / 2, radius + thick / 2,
             fminf(from, to), fmaxf(from, to), 32, color);

    const float a = to * DEG2RAD, head = fminf(thick * 2.4f, 9 + thick * 0.8f);
    const Vector2 radial  = { cosf(a), sinf(a) };
    const Vector2 forward = { -sinf(a) * sign, cosf(a) * sign };
    const Vector2 end   = { c.x + radial.x * radius, c.y + radial.y * radius };
    const Vector2 tip   = { end.x + forward.x * head * 1.3f, end.y + forward.y * head * 1.3f };
    const Vector2 outer = { end.x + radial.x * head, end.y + radial.y * head };
    const Vector2 inner = { end.x - radial.x * head, end.y - radial.y * head };
    /* DrawTriangle exige un ordre antihoraire, qui dépend du sens de l'arc. */
    if (sign > 0) DrawTriangle(outer, inner, tip, color);
    else          DrawTriangle(inner, outer, tip, color);
}

void ui_rotation_icon(Vector2 c, float radius, int dir, Color color)
{
    if (dir == ROT_CW) ui_arc_arrow(c, radius, -200, 40, radius * 0.24f, color);
    else               ui_arc_arrow(c, radius, 20, -220, radius * 0.24f, color);
}
