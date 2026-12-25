/* ============================================================================
 * timing.c — Horloge monotone portable
 * ----------------------------------------------------------------------------
 * Une horloge monotone ne recule jamais (contrairement à l'heure du système) :
 * c'est indispensable pour respecter un budget de réflexion.
 * ========================================================================== */
#ifdef _WIN32
#include <windows.h>
#else
#define _POSIX_C_SOURCE 199309L
#include <time.h>
#endif
#include "timing.h"

#ifdef _WIN32
double time_now_ms(void)
{
    LARGE_INTEGER freq, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
}
#else
double time_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1.0e6;
}
#endif
