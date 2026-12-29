/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* voice.h -- the sound of one LITE voice (part of lite.cpp).
 *
 *   oscillator bank -> 2x upsampling -> drive + ladder filter -> 2x downsampling -> amp envelope, pan
 *
 * Envelopes, LFOs, pitch and filter settings move once per 16 samples and glide in between, so the
 * inner loops only add and multiply. Every oscillator of a voice (unison copies of 1 and 2, the sub)
 * is a lane, four lanes to a register. The filter takes four voices at a time (see simd.h). */
#define CTL 16
#define UNI 8
#define LANES (2 * UNI + 4)
enum { ST_FREE, ST_ATT, ST_DEC, ST_SUS, ST_REL };
enum { D_FILTER, D_PITCH, D_POS, D_LEVEL, D_PAN, D_FM };

struct Voice {
    uint8_t  st, fst, track, note, dying, fresh;
    int32_t  delay, gate;                 /* samples until the start / until the release (< 0 = held) */
    uint32_t age, rng;
    float    vel, semi, to;               /* pitch in semitones, and where it glides */
    float    env, fe, kill;               /* amp envelope, filter envelope, fade of a stolen voice */
    float    al, ar;                      /* gains at the end of the last block */
    float    lfo[2], hold[2][2];          /* phases; RANDOM shape: last and next value */
    float    tune, warm;                  /* what an analog voice card would be off by: cents, filter */
    float    G, inv, kS;                  /* filter coefficients at the end of the last block */
    uint32_t ph[LANES];
    float    z[2][16];                    /* per side: 4 ladder stages, 6 up, 6 down */
};

/* what a channel's settings mean, worked out once per call */
struct Chan {
    int   t1, t2, uni, fm, mono, dest[2], shape[2], fst_on, step;
    float rel1[UNI], rel2[UNI], gl1[UNI], gr1[UNI], gl2[UNI], gr2[UNI];       /* unison: pitch ratios and pan */
    float pos1, pos2, sub, noise, fmamt, cut, res, envamt, velf, key, curve, depth, glide, penv, posenv;
    float att, dec, sus, rel, fatt, fdec, fsus, frel, linc[2], lamt[2];       /* per-second rates */
    float pre, post, mix[5], chorus;
    double bpm;
};

static float lt_ln2_time(float v) { return .001f * exp2f(11.965784f * v); }   /* 1 ms .. 4 s */
static inline float knob_cut_hz(float v) { return 30.f * exp2f(9.2288187f * v); }   /* 30 Hz .. 18 kHz */
static inline float rnd(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return (int32_t)*s * (1.f / 2147483648.f); }
static inline float softf(float x) { x = x > 1.5f ? 1.5f : x < -1.5f ? -1.5f : x; return x - x * x * x * (4.f / 27); }
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static const float FMIX[LITE_FILTERS][5] = {          /* weights of the drive stage and the four poles */
    { 0, 0, 0, 0, 1 },          /* LP 24 */
    { 0, 0, 1, 0, 0 },          /* LP 12 */
    { 0, 2, -2, 0, 0 },         /* BP 12 */
    { 0, 0, 4, -8, 4 },         /* BP 24 */
    { 1, -2, 1, 0, 0 },         /* HP 12 */
    { 1, -4, 6, -4, 1 },        /* HP 24 */
    { 1, -2, 2, 0, 0 },         /* NOTCH */
    { 1, -4, 8, -8, 4 },        /* PHASER: two notches */
    { .2f, 0, 0, 0, .9f } };    /* LP + DRY: keeps an edge while the cutoff is low */
const char *const lite_filter_name[LITE_FILTERS] = { "LP 24", "LP 12", "BP 12", "BP 24", "HP 12", "HP 24", "NOTCH", "PHASER", "LP + DRY" };

static float lfo_at(int shape, float ph, const float hold[2]) {
    switch (shape) {
    case 0: return sinf(6.2831853f * ph);
    case 1: return 1 - 4 * fabsf(ph - .5f);
    case 2: return ph < .5f ? 1.f : -1.f;
    case 3: return 2 * ph - 1;
    default: { float x = ph < .25f ? ph * 4 : 1; return hold[0] + (hold[1] - hold[0]) * x * x * (3 - 2 * x); }
    }
}
/* one step of an envelope over dt seconds; the attack bends like a charging capacitor */
static inline float env_run(uint8_t &st, float e, float dt, float att, float dec, float sus, float rel, float floor_) {
    switch (st) {
    case ST_ATT: e += (1.27f - e) * (1 - expf(-dt * att)); if (e >= 1) { e = 1; st = ST_DEC; } break;
    case ST_DEC: e = sus + (e - sus) * expf(-dt * dec); if (e - sus < 2e-4f) st = sus < 2e-4f ? (uint8_t)ST_FREE : (uint8_t)ST_SUS; break;
    case ST_SUS: e = sus; break;
    case ST_REL: e *= expf(-dt * rel); if (e < floor_) { e = 0; st = ST_FREE; } break;
    }
    return e;
}

/* the oscillators of one voice, samples off .. n of this block, into L and R */
static void render_osc(Voice &v, const Chan &c, float semi, float p1, float p2, float fm, int off, int n, float *L, float *R) {
    alignas(16) float wa[LANES], wb[LANES], gl[LANES], gr[LANES];
    alignas(16) uint32_t inc[LANES], phase[LANES];
    int slot[LANES];                                       /* where v.ph keeps this lane: a role never loses its phase */
    alignas(16) int32_t sh[LANES], fs[LANES];
    const int16_t *tab[LANES];
    const float hz = 440.f * exp2f((semi - 69) * (1 / 12.f)), k32 = 4294967296.f / lt_rate;
    int lanes = 0;
    auto lane = [&](int home, int t, float pos, float f, float top, float left, float right) {
        float x = pos * (LT_FRAMES - 1); int fr = (int)x; if (fr > LT_FRAMES - 2) fr = LT_FRAMES - 2; x -= fr;
        int lev = lt_level(top), i = lanes++;
        tab[i] = lt_row(t, lev, fr); sh[i] = lt_bits[lev] - 32; fs[i] = lt_bits[lev];
        inc[i] = (uint32_t)(int64_t)(f * k32); slot[i] = home; phase[i] = v.ph[home];
        wa[i] = (1 - x) * lt_gain[t][fr]; wb[i] = x * lt_gain[t][fr + 1]; gl[i] = left; gr[i] = right;
    };
    auto pad = [&] { while (lanes & 3) { int i = lanes++; tab[i] = lt_row(1, LT_LEVELS - 1, 0); sh[i] = 9 - 32; fs[i] = 9; inc[i] = 0; slot[i] = LANES - 1; phase[i] = 0; wa[i] = wb[i] = gl[i] = gr[i] = 0; } };
    auto osc1 = [&] { if (c.t1) for (int k = 0; k < c.uni; k++) lane(k, c.t1, p1, hz * c.rel1[k], hz * c.rel1[c.uni - 1] * (1 + fm * 4), c.gl1[k], c.gr1[k]); };
    auto osc2 = [&] { if (c.t2) for (int k = 0; k < c.uni; k++) lane(UNI + k, c.t2, p2, hz * c.rel2[k], hz * c.rel2[c.uni - 1], c.gl2[k], c.gr2[k]); };
    int g2 = 0;                                            /* FM: oscillator 2 comes first, in groups of its own */
    if (c.fm && c.t1 && c.t2) { osc2(); pad(); g2 = lanes / 4; osc1(); } else { osc1(); osc2(); }
    if (c.sub > 0) lane(2 * UNI, 1, 0, hz * .5f, hz * .5f, c.sub, c.sub);
    pad();
    F4 al[CTL], ar[CTL], mod[2][CTL];
    for (int i = off; i < n; i++) al[i] = ar[i] = f4(0);
    const F4 fmk = f4(fm * 1.4f);
    for (int g = 0; g < lanes / 4; g++) {
        const int b = g * 4;
        U4 ph = loadu(phase + b); const U4 dp = loadu(inc + b);
        const I4 s = loadi(sh + b), f = loadi(fs + b);
        const F4 xa = load(wa + b), xb = load(wb + b), l = load(gl + b), r = load(gr + b);
        const F4 *m = g2 && g >= g2 && g < 2 * g2 ? mod[g - g2] : nullptr;
        F4 *keep = g < g2 ? mod[g] : nullptr;
        for (int i = off; i < n; i++) {
            F4 x, y;
            fetch(tab + b, m ? ph + cycles(m[i] * fmk) : ph, s, f, &x, &y);
            x = mla(x * xa, y, xb);
            if (keep) keep[i] = x;
            al[i] = mla(al[i], x, l); ar[i] = mla(ar[i], x, r);
            ph = ph + dp;
        }
        storeu(phase + b, ph);
    }
    for (int i = 0; i < lanes; i++) v.ph[slot[i]] = phase[i];
    for (int i = off; i < n; i++) { L[i] = hsum(al[i]); R[i] = hsum(ar[i]); }
    if (c.noise > 0) for (int i = off; i < n; i++) { L[i] += rnd(&v.rng) * c.noise; R[i] += rnd(&v.rng) * c.noise; }
}

/* Drive, ladder and gain for four stereo voices, n samples. x: 8 lanes per sample (L R per voice).
 * ka .. kd: the halfband's allpass coefficients (../notes: 60 dB, flat to 20 kHz). */
struct Coef { alignas(16) float G[8], dG[8], inv[8], dinv[8], kS[8], dkS[8], pre[8], amp[8], damp[8], mix[5][8]; };
static void render_filter(const float *x, float z[16][8], Coef &c, int n, F4 *out) {
    const F8 ka = f8(.1207321f), kb = f8(.3903622f), kc = f8(.6632020f), kd = f8(.8907868f), k15 = f8(1.5f), k427 = f8(4.f / 27), half = f8(.5f);
    F8 s1 = load8(z[0]), s2 = load8(z[1]), s3 = load8(z[2]), s4 = load8(z[3]);
    F8 a0 = load8(z[4]), a1 = load8(z[5]), a2 = load8(z[6]), b0 = load8(z[7]), b1 = load8(z[8]), b2 = load8(z[9]);
    F8 c0 = load8(z[10]), c1 = load8(z[11]), c2 = load8(z[12]), d0 = load8(z[13]), d1 = load8(z[14]), d2 = load8(z[15]);
    F8 G = load8(c.G), inv = load8(c.inv), kS = load8(c.kS), amp = load8(c.amp);
    const F8 dG = load8(c.dG), dinv = load8(c.dinv), dkS = load8(c.dkS), damp = load8(c.damp), pre = load8(c.pre);
    const F8 m0 = load8(c.mix[0]), m1 = load8(c.mix[1]), m2 = load8(c.mix[2]), m3 = load8(c.mix[3]), m4 = load8(c.mix[4]);
    auto ladder = [&](F8 in) {
        F8 sum = mla(s4, G, mla(s3, G, mla(s2, G, s1)));
        F8 u = soft(mls(in, kS, sum) * inv, k15, k427);
        F8 v = (u - s1) * G, y1 = v + s1; s1 = y1 + v;
        v = (y1 - s2) * G; F8 y2 = v + s2; s2 = y2 + v;
        v = (y2 - s3) * G; F8 y3 = v + s3; s3 = y3 + v;
        v = (y3 - s4) * G; F8 y4 = v + s4; s4 = y4 + v;
        return mla(mla(mla(mla(u * m0, y1, m1), y2, m2), y3, m3), y4, m4);
    };
    for (int i = 0; i < n; i++, x += 8) {
        F8 in = load8(x) * pre;
        F8 p = mla(a0, in - a1, ka), q = mla(b0, in - b1, kb); a0 = in; b0 = in;
        F8 e = mla(a1, p - a2, kc), o = mla(b1, q - b2, kd); a1 = p; a2 = e; b1 = q; b2 = o;
        G = G + dG; inv = inv + dinv; kS = kS + dkS; amp = amp + damp;
        F8 first = ladder(e), second = ladder(o);
        p = mla(c0, second - c1, ka); q = mla(d0, first - d1, kb); c0 = second; d0 = first;
        e = mla(c1, p - c2, kc); o = mla(d1, q - d2, kd); c1 = p; c2 = e; d1 = q; d2 = o;
        F8 y = (e + o) * half * amp;
        out[i] = out[i] + y.a + y.b;
    }
    store8(z[0], s1); store8(z[1], s2); store8(z[2], s3); store8(z[3], s4);
    store8(z[4], a0); store8(z[5], a1); store8(z[6], a2); store8(z[7], b0); store8(z[8], b1); store8(z[9], b2);
    store8(z[10], c0); store8(z[11], c1); store8(z[12], c2); store8(z[13], d0); store8(z[14], d1); store8(z[15], d2);
}
