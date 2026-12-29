/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* tables.h -- the LITE wavetables (part of lite.cpp).
 *
 * 24 tables of 8 frames; POSITION crossfades between neighbouring frames. Each frame is a list of up
 * to 1024 harmonics, turned into 21 versions with fewer and fewer of them, two per octave: a note
 * reads the version that keeps everything up to 20 kHz and folds nothing back below 16 kHz.
 * Rows hold {frame f, frame f + 1} side by side, so one load gets everything a sample needs.
 * Built at every start on all cores; about 13 MB. */
#define LT_FRAMES 8
#define LT_LEVELS 21
#define LT_HARM   1024
static const char *const LT_NAME[LITE_TABLES] = {
    "OFF", "SINE", "TRIANGLE", "SAW", "SQUARE", "PULSE", "ORGAN", "VOWEL", "BELL", "DIGITAL", "METAL", "SWEEP", "SUB",
    "SYNC SAW", "SYNC PULSE", "FM 1:1", "FM 1:2", "FM 1:5", "FOLD", "GROWL", "STRINGS", "CHOIR", "TINE", "REED", "HARMONICS" };
static int16_t *lt_mem;
static int lt_harm[LT_LEVELS], lt_bits[LT_LEVELS], lt_at[LT_LEVELS], lt_pair;   /* rows of one frame pair */
static float lt_gain[LITE_TABLES][LT_FRAMES];                                 /* equal loudness along POSITION */
static float lt_rate = 44100;

static inline const int16_t *lt_row(int t, int lev, int pair) { return lt_mem + 2 * (((size_t)(t - 1) * (LT_FRAMES - 1) + pair) * lt_pair + lt_at[lev]); }
static inline int lt_level(float hz) {                                        /* top harmonic under 0.62 x rate */
    int l = 0;
    while (l < LT_LEVELS - 1 && lt_harm[l] * hz > 0.62f * lt_rate) l++;
    return l;
}

struct Spec { float s[LT_HARM + 1], c[LT_HARM + 1]; };                         /* x = sum s sin(h t) + c cos(h t) */

static float tw_c[2048], tw_s[2048];                                          /* e^(-i 2 pi k / 4096) */
static void fft(float *re, float *im, int n) {                                /* in place, forward, power of two up to 4096 */
    for (int i = 1, j = 0; i < n; i++) {
        int b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (int len = 2; len <= n; len <<= 1) {
        int every = 4096 / len;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < len / 2; k++) {
                float *ar = re + i + k, *ai = im + i + k, *br = ar + len / 2, *bi = ai + len / 2, wr = tw_c[k * every], wi = tw_s[k * every];
                float xr = *br * wr - *bi * wi, xi = *br * wi + *bi * wr;
                *br = *ar - xr; *bi = *ai - xi; *ar += xr; *ai += xi;
            }
    }
}
/* a step of height J at phase x: all harmonics at once. Saws, pulses and sync are sums of steps. */
static void step(Spec &o, double x, double J) {
    double wr = cos(2 * M_PI * x), wi = sin(2 * M_PI * x), r = 1, i = 0;
    for (int h = 1; h <= LT_HARM; h++) {
        double t = r * wr - i * wi; i = r * wi + i * wr; r = t;
        double k = J / (M_PI * h);
        o.s[h] += (float)(k * r); o.c[h] -= (float)(k * i);
    }
}
template <class F> static void wave(Spec &o, F fn) {                          /* a smooth cycle given as a function */
    const int N = 4096;
    static thread_local float re[N], im[N];
    for (int i = 0; i < N; i++) { re[i] = (float)fn(2 * M_PI * i / N); im[i] = 0; }
    fft(re, im, N);
    for (int h = 1; h <= LT_HARM; h++) { o.c[h] = re[h] * 2 / N; o.s[h] = -im[h] * 2 / N; }
}
static inline double bump(double h, double c, double w) { double d = (h - c) / w; return exp(-d * d); }
static inline double peak(double h, double c, double q) { double d = (h / c - c / h) * q; return 1 / sqrt(1 + d * d); }
static float hash01(int a, int b) { uint32_t x = (uint32_t)a * 2654435761u ^ (uint32_t)b * 1597334677u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; return (x & 0xffff) / 65535.f; }

static void spectrum(int t, float p, Spec &o) {                               /* p = 0 .. 1 along POSITION */
    memset(&o, 0, sizeof o);
    static const float VOW[5][4] = { { 730, 1090, 2440, 3400 }, { 530, 1840, 2480, 3500 }, { 270, 2290, 3010, 3700 }, { 570, 840, 2410, 3300 }, { 300, 870, 2240, 3200 } };
    auto put = [&](int h, double a, double ph) { if (h >= 1 && h <= LT_HARM) { o.s[h] += (float)(a * cos(ph)); o.c[h] += (float)(a * sin(ph)); } };
    auto each = [&](auto amp, float spread, int seed) { for (int h = 1; h <= LT_HARM; h++) { double a = amp(h); if (a > 1e-6) put(h, a, spread * 2 * M_PI * hash01(h, seed)); } };
    auto shade = [&](double top) { for (int h = 1; h <= LT_HARM; h++) { double k = 1 / sqrt(1 + pow(h / top, 4)); o.s[h] *= (float)k; o.c[h] *= (float)k; } };
    double open = 3 * pow(400, p);                                            /* soft to open: 3 .. 1200 harmonics */
    switch (t) {
    case 1: wave(o, [&](double x) { double y = 0; for (int k = 0; k < 24; k++) y = .5 * (y + sin(x + 1.25 * p * y)); return y; }); break;
    case 2: for (int h = 1; h <= LT_HARM; h += 2) put(h, ((h / 2) & 1 ? -1. : 1.) / pow(h, 2 - .75 * p), 0); break;
    case 3: step(o, 0, 1); shade(open); break;
    case 4: step(o, 0, 1); step(o, .5, -1); shade(open); break;
    case 5: { double w = .5 - .455 * p; step(o, .5 - w / 2, 1); step(o, .5 + w / 2, -1); break; }
    case 6: { static const int DH[9] = { 1, 3, 2, 4, 6, 8, 10, 12, 16 };
        static const float A[3][9] = { { 1, .1f, .5f, 0, 0, 0, 0, 0, 0 }, { 1, .8f, 1, .4f, 0, .25f, 0, 0, 0 }, { .9f, .7f, .9f, .8f, .7f, .8f, .5f, .6f, .8f } };
        float x = p * 2; int i = x >= 1; x -= i;
        for (int k = 0; k < 9; k++) put(DH[k], A[i][k] + (A[i + 1][k] - A[i][k]) * x, 0);
        break; }
    case 7: case 21: { float x = p * (t == 7 ? 4 : 2); int i = (int)x; if (i > 3) i = 3; x -= i;
        static const int CH[4] = { 4, 3, 0, 0 };                              /* CHOIR: oo - oh - ah */
        const float *a = VOW[t == 7 ? i : CH[i]], *b = VOW[t == 7 ? i + 1 : CH[i + 1]];
        each([&](int h) { double s = 0; static const float G[4] = { 1, .6f, .28f, .14f };
            for (int k = 0; k < 4; k++) { double f = a[k] * pow(b[k] / a[k], x) / 140; s += G[k] * peak(h, f, t == 7 ? 5 : 3.2); }
            return s * pow(h, t == 7 ? -.35 : -.6) + (h == 1 ? .25 : 0); }, t == 7 ? 0 : 1, 21);
        break; }
    case 8: { static const int H[10] = { 1, 4, 7, 10, 13, 17, 22, 27, 34, 41 }; for (int k = 0; k < 10; k++) put(H[k], pow(.32 + .5 * p, k * .8) * (k ? 1 : 1.2), k * 1.3); break; }
    case 9: each([&](int h) { double x = p * 5; int i = (int)x; if (i > 4) i = 4; x -= i; double a = pow(hash01(h, 90 + i), 3), b = pow(hash01(h, 91 + i), 3); return h > 160 ? 0 : (a + (b - a) * x + (h == 1 ? .6 : 0)) / pow(h, .75); }, 0, 0); break;
    case 10: wave(o, [&](double x) { double i = .4 + 3.4 * p; return sin(x + i * sin(7 * x) * .7 + i * .5 * sin(11 * x)); }); break;
    case 11: { double c = 2 * pow(32, p); each([&](int h) { return (1 / sqrt(1 + pow(h / c, 4)) + 3.2 * peak(h, c, 4)) / h; }, 0, 0); break; }
    case 12: put(1, 1, 0); put(2, .55 * p, 0); put(3, .35 * p, 0); put(4, .12 * p * p, 0); break;
    case 13: { double r = 1 + 6 * p, x; int k = 1;                            /* r cycles, cut off when the note's cycle restarts */
        for (; (x = k / r) < 1 - 1e-6; k++) step(o, x, -1);
        step(o, 0, -(r - (k - 1))); shade(700); break; }
    case 14: { double r = 2 + 9 * p, x; int up = 1;
        for (int k = 1; (x = k / r) < 1 - 1e-6; k++) { step(o, x, up ? -1 : 1); up = !up; }
        if (!up) step(o, 0, 1);
        shade(700); break; }
    case 15: wave(o, [&](double x) { return sin(x + 5.5 * p * sin(x)); }); break;
    case 16: wave(o, [&](double x) { return sin(x + 5 * p * sin(2 * x)); }); break;
    case 17: wave(o, [&](double x) { return sin(x + 3.2 * p * sin(5 * x)) + .25 * sin(x); }); break;
    case 18: wave(o, [&](double x) { double g = 1.2 + 9 * p; return sin(g * sin(x) + .35 * p); }); break;
    case 19: wave(o, [&](double x) { double m = 3.5 * sin(x + .6) * (.35 + p); return sin(x + m + 1.8 * p * sin(3 * x + m)) + .4 * sin(2 * x + 2.5 * p * sin(x)); }); break;
    case 20: each([&](int h) { double a = 1 / pow(h, 1.05); return a * (.35 + .65 * fabs(cos(M_PI * h * (.11 + .17 * p)))) * (h == 1 ? .8 : 1); }, 1, 5); break;
    case 22: put(1, 1, 0); put(2, .16 + .3 * p, 0); put(3, .05 + .16 * p, 0); put(4, .1 * p, 0); put(14, .04 + .3 * p, 0); put(15, .16 * p, .5); put(28, .09 * p, 0); break;
    case 23: { double w = .12 - .06 * p; step(o, .5 - w, 1); step(o, .5 + w, -1); for (int h = 1; h <= LT_HARM; h++) { double k = peak(h, 5 + 9 * p, 1.2) + .25; o.s[h] *= (float)k; o.c[h] *= (float)k; } shade(260); break; }
    case 24: { double c = 1 + 15 * p; each([&](int h) { return bump(h, c, .85) + .5 * bump(h, 2 * c, 1.2) * p + (h == 1 ? .5 : 0); }, 0, 0); break; }
    }
}

static void table_layout(void) {
    for (int k = 0; k < 2048; k++) { tw_c[k] = (float)cos(2 * M_PI * k / 4096); tw_s[k] = (float)-sin(2 * M_PI * k / 4096); }
    int at = 0;
    for (int l = 0; l < LT_LEVELS; l++) {
        lt_harm[l] = (int)(LT_HARM / pow(2, l * .5) + .5);
        lt_bits[l] = lt_harm[l] > 128 ? 11 : lt_harm[l] > 64 ? 10 : 9;
        lt_at[l] = at; at += (1 << lt_bits[l]) + 1;
    }
    lt_pair = at;
    if (!lt_mem) lt_mem = (int16_t *)malloc(sizeof(int16_t) * 2 * (size_t)lt_pair * (LT_FRAMES - 1) * (LITE_TABLES - 1));
}
static void table_build(int t) {                                              /* one table; tables are independent */
    static thread_local Spec sp[LT_FRAMES];
    static thread_local float re[2048], im[2048];
    float scale[LT_FRAMES];
    auto turn = [&](int f, int n, int top, float ka, float kb) {              /* frames f and f + 1 -> re, im: two real waves in one transform */
        memset(re, 0, sizeof(float) * n); memset(im, 0, sizeof(float) * n);
        const Spec &a = sp[f], &b = sp[f + 1];
        for (int h = 1; h <= top && h < n / 2; h++) {
            float ar = a.c[h] * ka * .5f, ai = a.s[h] * ka * .5f, br = b.c[h] * kb * .5f, bi = b.s[h] * kb * .5f;   /* conjugated: a forward transform inverts */
            re[h] = ar - bi; im[h] = ai + br; re[n - h] = ar + bi; im[n - h] = -ai + br;
        }
        fft(re, im, n);
    };
    for (int f = 0; f < LT_FRAMES; f++) spectrum(t, (float)f / (LT_FRAMES - 1), sp[f]);
    for (int f = 0; f < LT_FRAMES; f += 2) {
        turn(f, 1024, 256, 1, 1);
        for (int k = 0; k < 2; k++) {
            const float *x = k ? im : re; const Spec &q = sp[f + k]; double e = 0; float top = 1e-9f;
            for (int h = 1; h <= LT_HARM; h++) e += .5 * (q.s[h] * q.s[h] + q.c[h] * q.c[h]);
            for (int i = 0; i < 1024; i++) if (fabsf(x[i]) > top) top = fabsf(x[i]);
            scale[f + k] = .8f / top;                                         /* headroom for the ripple of the brighter versions */
            lt_gain[t][f + k] = (float)(.5 / (sqrt(e) + 1e-9)) / scale[f + k];
        }
    }
    for (int l = 0; l < LT_LEVELS; l++) {
        int n = 1 << lt_bits[l];
        for (int f = 0; f < LT_FRAMES; f += 2) {
            turn(f, n, lt_harm[l], scale[f], scale[f + 1]);
            for (int k = 0; k < 2; k++) {
                const float *x = k ? im : re; int g = f + k;
                for (int i = 0; i <= n; i++) {
                    float v = x[i & (n - 1)] * 32767.f; int16_t q = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : lrintf(v));
                    if (g < LT_FRAMES - 1) const_cast<int16_t *>(lt_row(t, l, g))[2 * i] = q;
                    if (g > 0) const_cast<int16_t *>(lt_row(t, l, g - 1))[2 * i + 1] = q;
                }
            }
        }
    }
}
