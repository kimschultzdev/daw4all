/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* drumgen.c -- makes drum hits: a style, a pad and a seed give one hit, always the same one. Another seed is a
 * variation of it. Every hit ends in silence, is free of DC and peaks where its pad belongs in a kit. */
#include "library.h"
#include <math.h>
#include <stdlib.h>

extern int g_rate;
const char *const drumgen_style[GEN_STYLES] = { "TECHNO", "HARD TECHNO", "GABBER", "PSYTRANCE", "DEEP HOUSE", "ELECTRO", "8-BIT GAME" };
enum { TECHNO, HARD, GABBER, PSY, DEEP, ELECTRO, CHIP };
/* kick: where its pitch ends and starts (Hz), how fast it gets there and how long it rings (s), drive, click; then the length of the
 * hats, the brightness of the noises, the tone of the snare */
static const struct { float f0, f1, fall, ring, drive, click, hat, bright, snare; } ST[GEN_STYLES] = {
    { 47, 330, .030f, .36f, 1.6f, .25f, .050f, 1.00f, 190 }, { 49, 520, .034f, .34f, 6.0f, .45f, .040f, 1.10f, 215 }, { 54, 900, .050f, .42f, 16.f, .50f, .035f, 1.15f, 240 },
    { 50, 760, .016f, .20f, 2.2f, .55f, .034f, 1.20f, 230 }, { 45, 210, .034f, .42f, 1.2f, .12f, .060f, .80f, 175 }, { 46, 260, .045f, .55f, 1.5f, .20f, .055f, .95f, 185 }, { 52, 700, .050f, .22f, 1.0f, .00f, .045f, 1.00f, 220 } };
typedef struct { uint32_t s; } Rnd;
static float rnd(Rnd *r) { r->s ^= r->s << 13; r->s ^= r->s >> 17; r->s ^= r->s << 5; return (float)(r->s >> 8) / 16777216.f; }
static float vary(Rnd *r, float by) { return powf(2, (rnd(r) * 2 - 1) * by); }          /* a factor around 1, `by` octaves either way */
typedef struct { float a1, a2, a3, k, s1, s2; } Svf;
static void tune(Svf *f, float hz, float q) { const float top = g_rate * .45f, g = tanf(3.14159265f * (hz > top ? top : hz) / g_rate); f->k = 1 / q; f->a1 = 1 / (1 + g * (g + f->k)); f->a2 = g * f->a1; f->a3 = g * f->a2; }
static void run(Svf *f, float x, float *lo, float *bp, float *hi) { const float v3 = x - f->s2, b = f->a1 * f->s1 + f->a2 * v3, l = f->s2 + f->a2 * f->s1 + f->a3 * v3; f->s1 = 2 * b - f->s1; f->s2 = 2 * l - f->s2; *lo = l; *bp = f->k * b; *hi = x - f->k * b - l; }

int drumgen(int style, int pad, uint32_t seed, float **out) {
    enum { CHH, OHH, CLAP, RIM, SNARE, KICK, TOML, CRASH, RIDE, SHAKE, TAMB, BELL, TOMM, TOMH, CONGA, CLAVE };
    static const float LEVEL[16] = { .50f, .48f, .72f, .60f, .80f, .95f, .80f, .50f, .42f, .40f, .42f, .48f, .78f, .74f, .66f, .52f };
    if (style < 0 || style >= GEN_STYLES) style = 0;
    Rnd r = { (seed * 2654435761u) ^ (uint32_t)(pad * 7919 + style * 104729 + 1) }; if (!r.s) r.s = 1; for (int i = 0; i < 8; i++) rnd(&r);
    const float hat = ST[style].hat * vary(&r, .35f), bright = ST[style].bright * vary(&r, .12f), pitch = vary(&r, .10f), len = vary(&r, .25f);
    static const float SECS[16] = { .25f, .9f, .6f, .14f, .5f, .9f, .8f, 2.4f, 1.8f, .2f, .4f, .6f, .7f, .6f, .45f, .12f };
    int n = (int)(SECS[pad & 15] * (pad == KICK ? 1.2f : len > 1 ? len : 1) * g_rate); float *o = calloc((size_t)n * 2, sizeof *o); if (!o) return 0;
    const int chip = style == CHIP; Svf a = { 0 }, b = { 0 }; double ph = 0, ph2 = 0, mp[6] = { 0 }; uint32_t lfsr = 0x7fff; float held = 0, hold = 0;
    static const float METAL[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.f, 800.f };
    const float low = pad == TOML ? 82 : pad == TOMM ? 118 : pad == TOMH ? 165 : 230, drive = ST[style].drive * vary(&r, .3f), off = style == GABBER ? .25f : .0f;
    tune(&a, (pad == CLAP ? 1150 : pad == SNARE ? 1900 : pad == SHAKE || pad == TAMB ? 6500 : pad == BELL ? 850 : pad == RIDE ? 6000 : 7600) * bright * (style == DEEP && pad != BELL ? .85f : 1), pad == CLAP ? 1.3f : pad == BELL ? 2.f : .8f);
    tune(&b, pad == KICK ? (style == GABBER ? 6500 : style == HARD ? 5000 : 9000) : 11000 * bright, .7f);
    for (int i = 0; i < n; i++) {
        const float t = (float)i / g_rate; float x = 0, lo, bp, hi, w = rnd(&r) * 2 - 1;
        if (chip) { hold += (pad == CHH || pad == OHH || pad == SHAKE ? 30000 : pad == SNARE || pad == CLAP ? 13000 : 20000) * pitch / g_rate; while (hold >= 1) { hold -= 1; const uint32_t bit = (lfsr ^ lfsr >> (pad == BELL || pad == RIDE ? 6 : 1)) & 1; lfsr = lfsr >> 1 | bit << 14; held = lfsr & 1 ? 1 : -1; } w = held; }
        switch (pad & 15) {
        case KICK: {
            const float f = ST[style].f0 * pitch + (ST[style].f1 - ST[style].f0) * expf(-t / ST[style].fall); ph += f / g_rate;
            const float amp = expf(-t / (ST[style].ring * len * .55f)) * (t < .0008f ? t / .0008f : 1);
            x = chip ? 4 * fabsf((float)(ph - floor(ph)) - .5f) - 1 : sinf(6.2831853f * (float)ph);
            if (chip) x = roundf(x * 7.5f) / 7.5f;
            x = tanhf((x * amp + off * amp) * drive) - tanhf(off * amp * drive);
            if (style == GABBER) x = tanhf(x * 1.4f + .35f * sinf(6.2831853f * (float)ph * 2) * amp);
            run(&b, x, &lo, &bp, &hi); x = chip ? x : lo; x += w * ST[style].click * expf(-t / .0022f) * .5f; x *= 1 - expf(-(n - i) / (.02f * g_rate)); break; }
        case SNARE: {
            const float f = ST[style].snare * pitch * (1 + .9f * expf(-t / .012f)); ph += f / g_rate; ph2 += f * 1.62 / g_rate;
            const float body = (sinf(6.2831853f * (float)ph) + .6f * sinf(6.2831853f * (float)ph2)) * expf(-t / (.055f * len)); run(&a, w, &lo, &bp, &hi);
            x = chip ? w * expf(-t / (.075f * len)) * .8f + (body > 0 ? .4f : -.4f) * expf(-t / .03f) : body * .75f + (hi * .8f + bp * .5f) * expf(-t / ((style == DEEP ? .07f : style == GABBER || style == HARD ? .13f : .1f) * len));
            if (style == HARD || style == GABBER) x = tanhf(x * 2.5f); break; }
        case CLAP: {
            float e = 0; for (int k = 0; k < 4; k++) { const float d = t - k * .0105f * len; if (d >= 0) e = k < 3 ? expf(-d / .0035f) : fmaxf(e, .9f * expf(-d / (.085f * len))); }
            run(&a, w, &lo, &bp, &hi); x = (chip ? w * .6f : bp * 1.6f + hi * .25f) * e; if (style == HARD || style == GABBER) x = tanhf(x * 3); break; }
        case CHH: case OHH: case CRASH: case RIDE: {
            float m = 0; for (int k = 0; k < 6; k++) { mp[k] += METAL[k] * (pad == RIDE ? 1.25f : 1.9f) * pitch / g_rate; m += mp[k] - floor(mp[k]) < .5 ? 1 : -1; }
            const float noisy = pad == CRASH ? .75f : style == DEEP ? .6f : .4f, d = pad == CHH ? hat : pad == OHH ? hat * 5.5f : pad == CRASH ? .55f * len : .42f * len;
            run(&a, chip ? w : m / 6 * (1 - noisy) + w * noisy, &lo, &bp, &hi);
            x = (chip ? hi * .6f + w * .3f : hi) * expf(-t / d); if (pad == RIDE) x = x * .6f + .35f * sinf(6.2831853f * 3150 * pitch * t) * expf(-t / .25f) * (1 + .2f * m / 6);
            if (pad == OHH) x *= 1 - expf(-(n - i) / (.05f * g_rate)); break; }
        case TOML: case TOMM: case TOMH: case CONGA: {
            const float f = low * pitch * (1 + (chip ? 2.2f : .75f) * expf(-t / (pad == CONGA ? .012f : .045f))); ph += f / g_rate;
            x = (chip ? 4 * fabsf((float)(ph - floor(ph)) - .5f) - 1 : sinf(6.2831853f * (float)ph)) * expf(-t / ((pad == CONGA ? .09f : .17f) * len)) + w * .12f * expf(-t / .004f);
            if (style == HARD || style == GABBER) x = tanhf(x * 2.4f); break; }
        case SHAKE: case TAMB: {
            run(&a, w, &lo, &bp, &hi); const float e = pad == SHAKE ? (t < .018f ? t / .018f : expf(-(t - .018f) / .035f)) : expf(-t / .09f);
            x = hi * e; if (pad == TAMB) for (int k = 0; k < 3; k++) { mp[k] += (5100 + 1370 * k) * pitch / g_rate; x += .22f * sinf(6.2831853f * (float)mp[k]) * e; } break; }
        case BELL: {
            ph += 540 * pitch / g_rate; ph2 += 800 * pitch / g_rate; const float s = (ph - floor(ph) < .5 ? 1.f : -1.f) + (ph2 - floor(ph2) < .5 ? 1.f : -1.f);
            run(&a, s * .5f, &lo, &bp, &hi); x = (bp * 1.3f + s * .08f) * (.6f * expf(-t / .02f) + .4f * expf(-t / (.14f * len))); break; }
        case RIM: ph += 1680 * pitch / g_rate; ph2 += 455 * pitch / g_rate; x = (sinf(6.2831853f * (float)ph) * .8f + (ph2 - floor(ph2) < .5 ? .5f : -.5f)) * expf(-t / .0095f) + w * .3f * expf(-t / .003f); break;
        case CLAVE: ph += 2480 * pitch / g_rate; x = (chip ? (ph - floor(ph) < .5 ? .7f : -.7f) : sinf(6.2831853f * (float)ph)) * expf(-t / .022f); break;
        }
        o[2 * i] = x;
    }
    double dc = 0; float top = 1e-9f, was = 0, y = 0; const float c = expf(-6.2831853f * 18 / g_rate); (void)dc;       /* 18 Hz high pass: no DC, no rumble */
    for (int i = 0; i < n; i++) { const float x = o[2 * i]; y = x - was + c * y; was = x; const float e = n - i < 128 ? (n - i - 1) / 128.f : 1; o[2 * i] = y * e; if (fabsf(y * e) > top) top = fabsf(y * e); }
    const float g = LEVEL[pad & 15] / top; for (int i = 0; i < n; i++) { o[2 * i] *= g; o[2 * i + 1] = o[2 * i]; }
    while (n > g_rate / 50 && fabsf(o[2 * (n - 1)]) < 2e-5f) n--;
    *out = o; return n;
}
