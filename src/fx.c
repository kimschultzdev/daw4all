/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* fx.c -- the send effects. A return holds one of them and gives back the effect alone: the channels
 * keep their dry sound, so FLANGER and PHASER get their notches from the sum of the two.
 *
 * DELAY and REVERB are the two that every song before 1.3.4 has on FX A and FX B. Their arithmetic is
 * kept expression by expression, so those songs render the same samples.
 *
 * An effect nobody sends to stops being calculated once its tail has died away. */
#include "fx.h"
#include "song.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define DLY_MAX (2 * 48000 + 64)
/* REVERB: 4 allpasses per side diffuse the input into an 8-line feedback delay network (13-56 ms at
 * 44.1 kHz). A Hadamard matrix mixes the lines without loss; each line's gain gives the RT60 SIZE asks
 * for and a one-pole low-pass is DAMP. */
#define NDIF 4
#define DIF_MAX 1400
#define FDN_N 8
#define FDN_MAX 6000
#define FDN_OUT 0.205f
#define MODM 4095                    /* chorus, flanger, resonator: short rings inside the delay memory */
static const int DIF_L[NDIF] = { 547, 433, 331, 199 }, DIF_R[NDIF] = { 571, 457, 349, 211 };
static const int FDN_LEN[FDN_N] = { 577, 797, 1051, 1307, 1601, 1913, 2203, 2477 };
static const float DIV[8] = { 0.25f, 0.5f, 0.75f, 1, 1.5f, 2, 3, 4 };   /* beats */
static const char *const DIV_NAME[8] = { "1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2", "3/4", "1 BAR" };
static const float LDIV[8] = { 16, 8, 4, 2, 1, .5f, 1 / 3.f, .25f };    /* beats per LFO cycle */
static const char *const LDIV_NAME[8] = { "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/8 T", "1/16" };

typedef struct {
    int   type, w, hold; long quiet; float fade;
    float d[2][DLY_MAX];
    float lp[2], hp[2], z[2][8], a, ph, t, gate, g;
    float dif[2][NDIF][DIF_MAX], fdn[FDN_N][FDN_MAX], flp[FDN_N];
    int   dif_i[2][NDIF], fdn_i[FDN_N];
} Unit;
static Unit U[NRETURNS];
static int dif_len[2][NDIF], fdn_len[FDN_N];
static float sr = 44100;

const char *const FX_NAME[NFX] = { "DELAY", "REVERB", "TAPE DELAY", "CHORUS", "FLANGER", "PHASER", "DRIVE", "BIT CRUSH", "GATED REVERB", "RESONATOR", "AUTO PAN", "LFO FILTER" };
const char *const FX_ABOUT[NFX] = {
    "Ping-pong echo in note lengths", "Diffuse room, 0.5 to 5.4 seconds", "Saturated echo with pitch drift", "Two swept taps per side",
    "Short swept comb with feedback", "Six swept allpass stages", "Soft clipper without aliasing", "Fewer bits, lower sample rate",
    "Big reverb, cut off after each hit", "Four combs tuned to the song's key", "Left / right in time with the song", "Low-pass swept in time with the song" };
static const char *const PNAME[NFX][3] = {
    { "TIME", "FEEDBACK", "TONE" }, { "SIZE", "DAMP", "PRE" }, { "TIME", "FEEDBACK", "WOW" }, { "RATE", "DEPTH", "WIDTH" },
    { "RATE", "DEPTH", "FEEDBACK" }, { "RATE", "DEPTH", "FEEDBACK" }, { "DRIVE", "TONE", "LOW CUT" }, { "BITS", "RATE", "TONE" },
    { "LENGTH", "DAMP", "THRESH" }, { "NOTE", "DECAY", "TONE" }, { "RATE", "DEPTH", "SHAPE" }, { "RATE", "CUTOFF", "RES" } };
static const uint8_t DEF[NFX][3] = { { 40, 50, 64 }, { 80, 60, 0 }, { 40, 70, 40 }, { 40, 70, 110 }, { 22, 90, 80 }, { 30, 90, 60 },
    { 60, 90, 20 }, { 70, 40, 127 }, { 50, 40, 50 }, { 42, 90, 80 }, { 72, 110, 0 }, { 40, 70, 60 } };
const uint8_t *fx_default(int t) { return DEF[(unsigned)t < NFX ? t : 0]; }
const char *fx_param_name(int t, int i) { return PNAME[(unsigned)t < NFX ? t : 0][i]; }

static float lfo_hz(int v) { return 0.05f * exp2f(v * (7.f / 127)); }                    /* 0.05 .. 6.4 Hz */
static float tone_hz(int v) { return 200 * exp2f(v * (6.6f / 127)); }                    /* 200 Hz .. 19 kHz */
static float crush_hz(int v) { return 44100 * exp2f(-v * (5.5f / 127)); }
static int   reson_note(int v, int key) { return 33 + (key + 3) % 12 + v * 36 / 127; }   /* from the key's root near A1 */
const char *fx_param_text(int t, int i, int v, int key, char *b, int n) {
    static const char *NN[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    switch (t * 4 + i) {
    case FX_DELAY * 4: case FX_TAPE * 4: return DIV_NAME[v * 8 / 128];
    case FX_PAN * 4: case FX_FILTER * 4: return LDIV_NAME[v * 8 / 128];
    case FX_REVERB * 4: snprintf(b, n, "%.1fs", 0.0285f * 6.9078f / -logf(0.7f + v / 127.f * 0.27f)); return b;
    case FX_REVERB * 4 + 2: snprintf(b, n, "%.0fms", v * (120.f / 127)); return b;
    case FX_CHORUS * 4: case FX_FLANGER * 4: case FX_PHASER * 4: snprintf(b, n, "%.2fHz", lfo_hz(v)); return b;
    case FX_DRIVE * 4: snprintf(b, n, "+%.0fdB", v * (36.f / 127)); return b;
    case FX_DRIVE * 4 + 2: snprintf(b, n, "%.0fHz", 20 * exp2f(v * (5.f / 127))); return b;
    case FX_CRUSH * 4: snprintf(b, n, "%.1f", 16 - v * (14.f / 127)); return b;
    case FX_CRUSH * 4 + 1: snprintf(b, n, "%.1fk", crush_hz(v) / 1000); return b;
    case FX_DRIVE * 4 + 1: case FX_CRUSH * 4 + 2: case FX_RESON * 4 + 2: case FX_FILTER * 4 + 1: { float h = tone_hz(v); snprintf(b, n, h < 1000 ? "%.0fHz" : "%.1fk", h < 1000 ? h : h / 1000); return b; }
    case FX_GATEVERB * 4: snprintf(b, n, "%.0fms", 60 * exp2f(v * (3.3f / 127))); return b;
    case FX_GATEVERB * 4 + 2: snprintf(b, n, "%.0fdB", -50 + v * (44.f / 127)); return b;
    case FX_RESON * 4: { int k = reson_note(v, key); snprintf(b, n, "%s%d", NN[k % 12], k / 12 - 1); return b; }
    }
    snprintf(b, n, "%d%%", v * 100 / 127);
    return b;
}

static inline void fwht8(float *v) {
    for (int h = 1; h < 8; h <<= 1)
        for (int i = 0; i < 8; i += h << 1)
            for (int j = i; j < i + h; j++) { float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
}
static inline float softc(float x) { x = x > 1.5f ? 1.5f : x < -1.5f ? -1.5f : x; return x - x * x * x * (4.f / 27); }
static inline float softi(float x) { float a = fabsf(x); return a > 1.5f ? 0.9375f + (a - 1.5f) : a * a * (0.5f - a * a * (1.f / 27)); }   /* its integral */
static inline float sine(float ph) {                                /* ph 0..1; within 0.1 % */
    float x = ph - 0.5f, y = x * (8 - 16 * fabsf(x));
    return -(y * (0.775f + 0.225f * fabsf(y)));
}
static inline float pole(float hz) { return 1 - expf(-6.2832f * hz / sr); }

void fx_init(int rate) {
    sr = (float)rate;
    for (int c = 0; c < 2; c++)
        for (int i = 0; i < NDIF; i++) {
            int n = (int)((c ? DIF_R : DIF_L)[i] * rate / 44100.0);
            dif_len[c][i] = n < 1 ? 1 : n > DIF_MAX ? DIF_MAX : n;
        }
    for (int i = 0; i < FDN_N; i++) { int n = (int)(FDN_LEN[i] * rate / 44100.0); fdn_len[i] = n < 1 ? 1 : n > FDN_MAX ? FDN_MAX : n; }
    memset(U, 0, sizeof U);
    for (int i = 0; i < NRETURNS; i++) { U[i].type = i == 0 ? FX_DELAY : FX_REVERB; U[i].fade = 1; }
}

/* the feedback delay network, `in` -> `out` (before FDN_OUT) */
static void reverb(Unit *u, float in[2][FX_BLOCK], float out[2][FX_BLOCK], float rt60, float rdamp, int n) {
    float g[FDN_N];
    for (int k = 0; k < FDN_N; k++) g[k] = expf(-6.9078f * fdn_len[k] / (rt60 * sr)) * 0.35355339f;
    for (int c = 0; c < 2; c++)                                      /* diffusers: a side at a time, the state stays in registers */
        for (int k = 0; k < NDIF; k++) {
            float *b = u->dif[c][k], *x = in[c]; int ix = u->dif_i[c][k]; const int len = dif_len[c][k];
            for (int i = 0; i < n; i++) {
                float y = b[ix];
                b[ix] = x[i] + y * 0.6f;
                x[i] = y - x[i] * 0.6f;
                if (++ix >= len) ix = 0;
            }
            u->dif_i[c][k] = ix;
        }
    for (int i = 0; i < n; i++) {
        float d[2] = { in[0][i], in[1][i] }, v[FDN_N];
        for (int k = 0; k < FDN_N; k++) v[k] = u->fdn[k][u->fdn_i[k]];
        out[0][i] = v[0] - v[2] + v[4] - v[6];
        out[1][i] = v[1] - v[3] + v[5] - v[7];
        for (int k = 0; k < FDN_N; k++) { u->flp[k] += (v[k] - u->flp[k]) * (1 - rdamp); v[k] = u->flp[k] * g[k]; }
        fwht8(v);
        for (int k = 0; k < FDN_N; k++) {
            u->fdn[k][u->fdn_i[k]] = v[k] + d[k & 1] * ((k & 2) ? -0.5f : 0.5f);
            if (++u->fdn_i[k] >= fdn_len[k]) u->fdn_i[k] = 0;
        }
    }
}
/* the phase of an LFO `beats` long: locked to the playhead, free while stopped */
static float synced(Unit *u, const FxSet *s, float beats, int n, float *inc) {
    *inc = (float)(1 / (beats * TPB * s->spt));
    if (s->playing) { double c = s->tick / (beats * TPB); u->ph = (float)(c - floor(c)); }
    float ph = u->ph;
    u->ph += *inc * n; u->ph -= floorf(u->ph);
    return ph;
}
static inline float ring(const float *b, int w, float back) {        /* linear read, `back` samples ago */
    int i = (int)back; float f = back - i, a = b[(w - i) & MODM], c = b[(w - i - 1) & MODM];
    return a + (c - a) * f;
}

float fx_render(int unit, const FxSet *s, float in[2][FX_BLOCK], float mix[2][FX_BLOCK], float ret, float *stem, int n) {
    Unit *u = &U[unit];
    const int type = s->type < NFX ? s->type : 0, *q = (int[3]){ s->p[0], s->p[1], s->p[2] };
    if (type != u->type) {                                           /* another effect: start empty, fade in */
        int dirty = u->quiet < DLY_MAX;
        if (dirty) memset(u, 0, sizeof *u);
        u->type = type; u->w = 0; u->fade = 0; u->quiet = 0;
    }
    float pk = 0;
    for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) { float a = fabsf(in[c][i]); if (a > pk) pk = a; }
    if (pk > 1e-7f) u->quiet = 0;
    else if (u->quiet > DLY_MAX) return 0;
    float out[2][FX_BLOCK], gain = ret;
    const float x = q[0] / 127.f, y = q[1] / 127.f, z = q[2] / 127.f;
    switch (type) {
    case FX_DELAY: {
        int dt = (int)(DIV[q[0] * 8 / 128] * TPB * s->spt);
        if (dt > DLY_MAX - 1) dt = DLY_MAX - 1;
        if (dt < 1) dt = 1;
        const float fb = q[1] / 127.f * 0.85f;
        float k = q[2] == 64 ? 0.45f : 0.45f * exp2f((q[2] - 64) / (q[2] < 64 ? 16.f : 54.f));
        if (k > 1) k = 1;
        int w = u->w, r = w - dt; if (r < 0) r += DLY_MAX;
        for (int i = 0; i < n; i++) {
            float dl = u->d[0][r], dr = u->d[1][r];
            u->lp[0] += (dl - u->lp[0]) * k; u->lp[1] += (dr - u->lp[1]) * k;
            u->d[0][w] = in[1][i] * 0.7f + u->lp[1] * fb;            /* cross-feed: ping-pong */
            u->d[1][w] = in[0][i] * 0.7f + u->lp[0] * fb;
            if (++w == DLY_MAX) w = 0;
            if (++r == DLY_MAX) r = 0;
            out[0][i] = dl; out[1][i] = dr;
        }
        u->w = w;
        break; }
    case FX_REVERB: {
        if (q[2]) {                                                  /* pre-delay */
            int dt = (int)(q[2] * (0.120f / 127) * sr), w = u->w;
            for (int i = 0; i < n; i++) {
                int r = w - dt; if (r < 0) r += DLY_MAX;
                for (int c = 0; c < 2; c++) { u->d[c][w] = in[c][i]; in[c][i] = u->d[c][r]; }
                if (++w == DLY_MAX) w = 0;
            }
            u->w = w;
        }
        reverb(u, in, out, 0.0285f * 6.9078f / -logf(0.7f + q[0] / 127.f * 0.27f), 0.15f + q[1] / 127.f * 0.6f, n);
        gain = FDN_OUT * ret;
        break; }
    case FX_TAPE: {
        float want = DIV[q[0] * 8 / 128] * TPB * (float)s->spt; if (want > DLY_MAX - 400) want = DLY_MAX - 400;
        if (u->t < 1) u->t = want;
        const float fb = y * 1.02f, wow = z * z * 0.0032f * sr, kl = pole(3800), kh = pole(120), slew = 1 - expf(-1 / (0.12f * sr));
        for (int i = 0; i < n; i++) {
            u->t += (want - u->t) * slew;                            /* a new time slides there, like a motor */
            u->ph += 0.7f / sr; if (u->ph >= 1) u->ph -= 1;
            u->a += 6.1f / sr; if (u->a >= 1) u->a -= 1;
            float back = u->t + wow * (1 + sine(u->ph) + 0.12f * sine(u->a)); int bi = (int)back; float f = back - bi;
            int r = u->w - bi; if (r < 0) r += DLY_MAX;
            int r1 = r ? r - 1 : DLY_MAX - 1;
            for (int c = 0; c < 2; c++) {
                float v = u->d[c][r] + (u->d[c][r1] - u->d[c][r]) * f;
                u->lp[c] += (v - u->lp[c]) * kl; u->hp[c] += (u->lp[c] - u->hp[c]) * kh;
                v = u->lp[c] - u->hp[c];
                u->d[c][u->w] = softc((in[c][i] * 0.8f + v * fb) * 1.1f) * (1 / 1.1f);
                out[c][i] = v;
            }
            if (++u->w == DLY_MAX) u->w = 0;
        }
        break; }
    case FX_CHORUS: case FX_FLANGER: {
        const int fl = type == FX_FLANGER;
        const float inc = lfo_hz(q[0]) / sr, ms = sr * 0.001f, base = fl ? 0.4f * ms : 7 * ms, dep = (fl ? 5.5f * y * y : 5 * y) * ms * 0.5f, fb = fl ? z * 0.92f : 0, side = fl ? 0.25f : 0.5f * z;
        for (int i = 0; i < n; i++) {
            u->ph += inc; if (u->ph >= 1) u->ph -= 1;
            u->t += (dep - u->t) * 0.002f;
            const int w = u->w = (u->w + 1) & MODM;
            for (int c = 0; c < 2; c++) {
                float p0 = u->ph + (c ? side : 0); if (p0 >= 1) p0 -= 1;
                float v;
                u->d[c][w] = in[c][i] + softc(u->z[c][0]) * fb;
                if (fl) v = ring(u->d[c], w, 1 + base + u->t * (1 + sine(p0)));
                else {
                    float p1 = p0 + 0.37f; if (p1 >= 1) p1 -= 1;
                    v = 0.7f * (ring(u->d[c], w, base + u->t * (1 + sine(p0))) + ring(u->d[c], w, base * 1.7f + u->t * (1 + sine(p1))));
                }
                u->z[c][0] = v; out[c][i] = v;
            }
        }
        break; }
    case FX_PHASER: {
        const float inc = lfo_hz(q[0]) / sr, fb = z * 0.85f;
        for (int at = 0; at < n; at += 16) {
            const int m = n - at < 16 ? n - at : 16;
            float a[2], da[2];
            for (int c = 0; c < 2; c++) {
                float p0 = u->ph + (c ? 0.25f : 0); if (p0 >= 1) p0 -= 1;
                float g = tanf(3.14159f * 700 * exp2f(2.4f * y * sine(p0)) / sr); a[c] = u->z[c][7]; da[c] = ((g - 1) / (g + 1) - a[c]) / m;
            }
            u->ph += inc * m; if (u->ph >= 1) u->ph -= 1;
            for (int c = 0; c < 2; c++) {
                float *st = u->z[c], k = a[c];
                for (int i = at; i < at + m; i++) {
                    k += da[c];
                    float v = in[c][i] + softc(st[6]) * fb;
                    for (int j = 0; j < 6; j++) { float o = k * v + st[j]; st[j] = v - k * o; v = o; }
                    st[6] = v; out[c][i] = v;
                }
                st[7] = k;
            }
        }
        break; }
    case FX_DRIVE: {                                                 /* antialiased by its integral: (F(x) - F(x1)) / (x - x1) */
        const float g = exp2f(x * 6), post = 0.6f / (0.35f + 0.65f * softc(0.3f * g)) * 0.7f, kl = pole(tone_hz(q[1])), kh = pole(20 * exp2f(z * 5));
        for (int c = 0; c < 2; c++) {
            float x1 = u->z[c][0], f1 = softi(x1), lp = u->lp[c], l2 = u->z[c][1], hp = u->hp[c];
            for (int i = 0; i < n; i++) {
                hp += (in[c][i] - hp) * kh;
                float v = (in[c][i] - hp) * g, f = softi(v), dx = v - x1;
                float o = fabsf(dx) > 0.01f ? (f - f1) / dx : softc(0.5f * (v + x1));
                x1 = v; f1 = f;
                lp += (o - lp) * kl; l2 += (lp - l2) * kl;
                out[c][i] = l2 * post;
            }
            u->z[c][0] = x1; u->z[c][1] = l2; u->lp[c] = lp; u->hp[c] = hp;
        }
        break; }
    case FX_CRUSH: {
        const float lev = exp2f(15 - x * 14), inv = 1 / lev, step = crush_hz(q[1]) / 44100, kl = pole(tone_hz(q[2]));
        for (int i = 0; i < n; i++) {
            u->ph += step;
            if (u->ph >= 1) { u->ph -= 1; for (int c = 0; c < 2; c++) u->z[c][0] = floorf(in[c][i] * lev + 0.5f) * inv; }
            for (int c = 0; c < 2; c++) { u->lp[c] += (u->z[c][0] - u->lp[c]) * kl; out[c][i] = u->lp[c]; }
        }
        break; }
    case FX_GATEVERB: {
        const float thr = powf(10, (-50 + z * 44) / 20), kg = 1 - expf(-1 / (0.006f * sr)); const int len = (int)(0.060f * exp2f(x * 3.3f) * sr);
        float e[FX_BLOCK];
        for (int i = 0; i < n; i++) { float a = fabsf(in[0][i]) + fabsf(in[1][i]); if (a > thr * 2) u->hold = len; e[i] = u->hold > 0; if (u->hold > 0) u->hold--; }
        reverb(u, in, out, 2.6f, 0.15f + y * 0.6f, n);
        for (int i = 0; i < n; i++) { u->gate += (e[i] - u->gate) * kg; out[0][i] *= u->gate; out[1][i] *= u->gate; }
        gain = FDN_OUT * 0.75f * ret;
        break; }
    case FX_RESON: {                                                 /* root, fifth, octave, tenth: two combs per side */
        const int8_t CHORD[4] = { 0, 7, 12, s->major ? 16 : 15 };
        const float root = 440 * exp2f((reson_note(q[0], s->key) - 69) / 12.f), kl = pole(tone_hz(q[2])), t60 = 0.08f * exp2f(y * 6);
        float len[4], fb[4];
        for (int k = 0; k < 4; k++) {
            float want = sr / (root * exp2f(CHORD[k] / 12.f)); if (want > MODM - 4) want = MODM - 4;
            len[k] = u->z[0][k] = u->z[0][k] < 1 ? want : u->z[0][k] + (want - u->z[0][k]) * 0.05f;
            fb[k] = expf(-6.9078f * len[k] / (t60 * sr));
        }
        for (int i = 0; i < n; i++) {
            const int w = u->w = (u->w + 1) & MODM; float o[4];
            for (int k = 0; k < 4; k++) {
                float *b = u->d[k & 1] + (k >> 1) * (MODM + 1), v = ring(b, w, len[k]);
                u->flp[k] += (v - u->flp[k]) * kl;
                b[w] = in[k & 1][i] * 0.22f + u->flp[k] * fb[k]; o[k] = v;
            }
            out[0][i] = o[0] + 0.7f * o[2] + 0.35f * o[1] + 0.35f * o[3]; out[1][i] = o[1] + 0.7f * o[3] + 0.35f * o[0] + 0.35f * o[2];
        }
        break; }
    case FX_PAN: {
        float inc, ph = synced(u, s, LDIV[q[0] * 8 / 128], n, &inc); const float hard = 1 + 14 * z * z;
        for (int i = 0; i < n; i++) {
            float v = sine(ph) * hard; v = (v > 1 ? 1 : v < -1 ? -1 : v) * y;
            u->g += (v - u->g) * 0.02f;                              /* 1 ms: a square pan does not click */
            ph += inc; if (ph >= 1) ph -= 1;
            out[0][i] = in[0][i] * (1 - (u->g > 0 ? u->g : 0)); out[1][i] = in[1][i] * (1 + (u->g < 0 ? u->g : 0));
        }
        break; }
    default: {                                                       /* FX_FILTER */
        float inc, ph = synced(u, s, LDIV[q[0] * 8 / 128], n, &inc); const float k = 2 - 1.9f * z, base = tone_hz(q[1]);
        for (int at = 0; at < n; at += 16) {
            const int m = n - at < 16 ? n - at : 16;
            float hz = base * exp2f(1.8f * sine(ph)); if (hz > sr * 0.45f) hz = sr * 0.45f;
            const float g1 = tanf(3.14159f * hz / sr), dg = u->g > 0 ? (g1 - u->g) / m : 0; float g = u->g > 0 ? u->g : g1;
            ph += inc * m; if (ph >= 1) ph -= 1;
            for (int i = at; i < at + m; i++) {
                g += dg;
                const float a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                for (int c = 0; c < 2; c++) {
                    float *st = u->z[c], v3 = in[c][i] - st[1], v1 = a1 * st[0] + a2 * v3, v2 = st[1] + a2 * st[0] + a3 * v3;
                    st[0] = 2 * v1 - st[0]; st[1] = 2 * v2 - st[1]; out[c][i] = softc(v2);
                }
            }
            u->g = g1;
        }
        break; }
    }
    if (u->fade < 1) for (int i = 0; i < n; i++) { u->fade += 1 / (0.02f * sr); if (u->fade > 1) u->fade = 1; out[0][i] *= u->fade; out[1][i] *= u->fade; }
    float top = 0;
    for (int c = 0; c < 2; c++)
        for (int i = 0; i < n; i++) { mix[c][i] += out[c][i] * gain; float a = fabsf(out[c][i]); if (a > top) top = a; }
    if (stem) for (int i = 0; i < n; i++) { stem[2 * i] = out[0][i] * gain; stem[2 * i + 1] = out[1][i] * gain; }
    if (top > 1e-7f) u->quiet = 0; else u->quiet += n;
    return top * gain;
}
