/* ============================================================================
 * ui_audio.c — Sons synthétisés en mémoire (aucun fichier externe)
 * ----------------------------------------------------------------------------
 * Chaque son est une onde calculée échantillon par échantillon. Sans carte
 * son, toutes les fonctions deviennent silencieusement inactives.
 * ========================================================================== */
#include <math.h>
#include <stdlib.h>
#include "ui_internal.h"

#define SAMPLE_RATE 44100
#define TWO_PI      6.2831853f

static Sound g_sounds[SOUND_COUNT];
static bool  g_ready;

/* Bois frappé : fréquence grave qui s'éteint très vite, avec une attaque. */
static float wave_place(float t)
{
    const float body = sinf(TWO_PI * 310.0f * t) * expf(-t * 38.0f);
    const float tap  = sinf(TWO_PI * 1240.0f * t) * expf(-t * 120.0f);
    return 0.7f * body + 0.35f * tap;
}

/* Glissement : deux notes très graves dont la hauteur monte légèrement. */
static float wave_rotate(float t)
{
    const float envelope = sinf(3.14159f * fminf(t / 0.30f, 1.0f));
    const float pitch = 150.0f + 130.0f * t;
    return envelope * (0.35f * sinf(TWO_PI * pitch * t)
                     + 0.18f * sinf(TWO_PI * pitch * 2.02f * t));
}

/* Accord de do majeur arpégé : do, mi, sol, do. */
static float wave_win(float t)
{
    static const float NOTES[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
    float v = 0;
    for (int i = 0; i < 4; i++) {
        const float local = t - 0.10f * (float)i;
        if (local > 0) v += sinf(TWO_PI * NOTES[i] * local) * expf(-local * 3.2f);
    }
    return 0.22f * v;
}

static float wave_tick(float t)
{
    return 0.30f * sinf(TWO_PI * 880.0f * t) * expf(-t * 90.0f);
}

static Sound synthesize(float (*wave)(float), float seconds)
{
    const unsigned count = (unsigned)(seconds * SAMPLE_RATE);
    int16_t *samples = malloc(count * sizeof *samples);
    if (!samples) return (Sound){ 0 };
    for (unsigned i = 0; i < count; i++) {
        const float v = wave((float)i / SAMPLE_RATE);
        samples[i] = (int16_t)(fmaxf(-1.0f, fminf(1.0f, v)) * 32000.0f);
    }
    const Wave w = { .frameCount = count, .sampleRate = SAMPLE_RATE,
                     .sampleSize = 16, .channels = 1, .data = samples };
    const Sound s = LoadSoundFromWave(w);      /* recopie les échantillons */
    free(samples);
    return s;
}

void audio_init(void)
{
    InitAudioDevice();
    g_ready = IsAudioDeviceReady();
    if (!g_ready) return;
    g_sounds[SOUND_TICK]   = synthesize(wave_tick,   0.08f);
    g_sounds[SOUND_PLACE]  = synthesize(wave_place,  0.16f);
    g_sounds[SOUND_ROTATE] = synthesize(wave_rotate, 0.30f);
    g_sounds[SOUND_WIN]    = synthesize(wave_win,    1.60f);
}

void audio_shutdown(void)
{
    if (!g_ready) return;
    for (int i = 0; i < SOUND_COUNT; i++) UnloadSound(g_sounds[i]);
    CloseAudioDevice();
    g_ready = false;
}

void audio_play(const App *app, SoundId id)
{
    if (g_ready && app->sound_on) PlaySound(g_sounds[id]);
}
