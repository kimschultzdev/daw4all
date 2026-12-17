/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* midiclock.c -- MIDI clock IN (see midiclock.h). One writer (the MIDI reader
 * thread), any number of readers. */
#include "midiclock.h"
#include <stdatomic.h>
#include <string.h>
#include <math.h>

#define FIT   48            /* pulses in the fit: two beats */
#define GAP   0.5           /* seconds without a pulse: the clock stopped, start the fit over */
#define JUMP  0.25          /* an interval this far from the fit, three times running, is a new tempo */

static MclkSnap S;          /* writer's copy */
static MclkSnap P;          /* published copy, guarded by g_seq */
static _Atomic unsigned g_seq;
static double g_t[FIT];     /* pulse times, ring */
static int    g_w, g_bad;
static double g_t_run;      /* when start / continue came: the downbeat is the first pulse after it */

static void publish(void) {
    unsigned s = atomic_load_explicit(&g_seq, memory_order_relaxed);
    atomic_store_explicit(&g_seq, s + 1, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
    P = S;
    atomic_store_explicit(&g_seq, s + 2, memory_order_release);
}

void mclk_reset(void) {
    memset(&S, 0, sizeof S);
    S.g_last = -1; S.g_start = -1;
    g_w = 0; g_bad = 0;
    publish();
}

/* least squares through the last n pulses: x = pulse index relative to the last one */
static void fit(void) {
    int n = S.n;
    if (n < 2) { S.a = S.t_last; return; }
    double mx = 0, mt = 0;
    for (int i = 0; i < n; i++) { mx += -i; mt += g_t[(g_w - 1 - i + FIT) % FIT]; }
    mx /= n; mt /= n;
    double sxx = 0, sxt = 0;
    for (int i = 0; i < n; i++) {
        double dx = -i - mx, dt = g_t[(g_w - 1 - i + FIT) % FIT] - mt;
        sxx += dx * dx; sxt += dx * dt;
    }
    double b = sxx > 0 ? sxt / sxx : 0;
    if (b <= 0) return;                         /* nonsense timestamps: keep the old fit */
    S.b = b; S.a = mt - b * mx;
}

static void pulse(double t) {
    if (S.g_last >= 0 && (t - S.t_last > GAP || t < S.t_last)) { S.n = 0; g_bad = 0; }   /* the clock was gone */
    /* the downbeat after a start / continue, and the master's clock had paused: the
       line starts again from here (the tempo it had is kept until new pulses refine it) */
    if (S.running && S.g_start < 0 && t >= g_t_run && S.b > 0 && t - S.t_last > 2 * S.b) { S.n = 0; g_bad = 0; }
    if (S.n >= 6 && S.b > 0) {
        double dt = t - S.t_last;
        if (fabs(dt - S.b) > JUMP * S.b) g_bad++; else g_bad = 0;
        if (g_bad >= 3) {                       /* a new tempo: keep only these last pulses */
            double keep[3] = { g_t[(g_w - 2 + FIT) % FIT], g_t[(g_w - 1 + FIT) % FIT], t };
            S.n = 0; g_w = 0; g_bad = 0;
            for (int i = 0; i < 2; i++) { g_t[g_w] = keep[i]; g_w = (g_w + 1) % FIT; S.n++; }
            t = keep[2];
        }
    }
    g_t[g_w] = t; g_w = (g_w + 1) % FIT;
    if (S.n < FIT) S.n++;
    S.g_last++;
    S.t_last = t;
    if (S.running && S.g_start < 0 && t >= g_t_run) S.g_start = S.g_last;   /* the first pulse after start is the downbeat */
    fit();
    publish();
}

void mclk_byte(uint8_t b, double t) {
    switch (b) {
    case 0xF8: pulse(t); break;
    case 0xFA: g_t_run = t; S.running = 1; S.pos0 = 0; S.g_start = -1; S.start_id++; publish(); break;
    case 0xFB: g_t_run = t; S.running = 1; S.pos0 = S.spp_beats; S.g_start = -1; S.start_id++; publish(); break;
    case 0xFC: S.running = 0; S.stop_id++; publish(); break;
    }
}

void mclk_spp(int sixteenths, double t) {
    (void)t;
    S.spp_beats = sixteenths / 4.0;
    S.spp_id++;
    publish();
}

int mclk_get(MclkSnap *out) {
    for (int tries = 0; tries < 4; tries++) {
        unsigned s1 = atomic_load_explicit(&g_seq, memory_order_acquire);
        if (s1 & 1) continue;
        MclkSnap c = P;
        atomic_thread_fence(memory_order_acquire);
        if (atomic_load_explicit(&g_seq, memory_order_relaxed) == s1) { *out = c; return 1; }
    }
    return 0;
}

double mclk_bpm(const MclkSnap *s, double now) {
    if (s->n < 6 || s->b <= 0 || now - s->t_last > GAP) return 0;
    return 60.0 / (24.0 * s->b);
}

double mclk_beat(const MclkSnap *s, double w) {
    if (!s->running || s->g_start < 0 || s->b <= 0) return s->pos0;
    double x = (w - s->a) / s->b;               /* pulses after the last one, on the fitted line */
    if (x > 48) x = 48;                         /* the audio is heard ~20-50 ms after the last pulse came: look ahead, but not past two beats */
    double g = (double)s->g_last + x;
    if (g < (double)s->g_start) g = (double)s->g_start;
    return s->pos0 + (g - (double)s->g_start) / 24.0;
}
