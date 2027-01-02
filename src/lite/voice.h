/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* voice.h -- the sound of one LITE voice (part of lite.cpp).
 *
 *   oscillator bank -> 2x upsampling -> drive + ladder filter -> 2x downsampling -> amp envelope, pan
 *
 * Envelopes, LFOs, pitch and filter settings move once per 16 samples and glide in between, so the
 * inner loops only add and multiply. Every oscillator of a voice (unison copies of 1 and 2, the sub)
 * is a lane, four lanes to a register. The filter takes four voices at a time, from any channels, in
 * three passes over the 16 samples (up, ladder, down): each pass fits in the 32 vector registers. */
#define CTL 16
#ifdef LITE_MCA                            /* marks for llvm-mca: cycles on a Cortex-A35 */
#define MCA_BEGIN(n) asm volatile("; LLVM-MCA-BEGIN " n)
#define MCA_END asm volatile("; LLVM-MCA-END")
#else
#define MCA_BEGIN(n)
#define MCA_END
#endif
#define UNI 8
#define LANES (2 * UNI + 4)
enum { ST_FREE, ST_ATT, ST_DEC, ST_SUS, ST_REL };
enum { D_FILTER, D_PITCH, D_POS, D_LEVEL, D_PAN, D_FM };

struct Voice {
    uint8_t  st, fst, track, note, dying, fresh;
    int32_t  delay, gate;                 /* samples until the start / until the release (< 0 = held) */
    uint32_t age, rng;
    float    accent;                      /* decaying acid filter kick */
    float    vel, semi, to;               /* pitch in semitones, and where it glides */
    float    env, fe, kill;               /* amp envelope, filter envelope, fade of a stolen voice */
    float    al, ar;                      /* gains at the end of the last block */
    float    lfo[2], hold[2][2];          /* phases; RANDOM shape: last and next value */
    float    tune, warm;                  /* what an analog voice card would be off by: cents, filter */
    float    G, inv, kS;                  /* filter coefficients at the end of the last block */
    uint32_t ph[LANES];
    float    z[16][2];                    /* 4 ladder stages, 6 up, 6 down; left and right */
    uint8_t  lev[2];                      /* the table versions oscillators 1 and 2 read */
};

/* what a channel's settings mean, worked out once per call */
struct Chan {
    int   t1, t2, uni, fm, mono, dest[2], shape[2], fst_on, step;
    alignas(16) float rel1[UNI], rel2[UNI], gl1[UNI], gr1[UNI], gl2[UNI], gr2[UNI];       /* unison: pitch ratios and pan; 0 = not used */
    float pos1, pos2, sub, noise, fmamt, cut, res, envamt, velf, key, curve, depth, glide, penv, posenv;
    float att, dec, sus, rel, fatt, fdec, fsus, frel, linc[2], lamt[2];       /* per-second rates */
    float pre, post, mix[5], chorus;
    float e16[6];                          /* what one block of 16 leaves: amp attack, decay, release, filter the same */
    int   lp24;                            /* plain low-pass */
    double bpm;
};

/* Quick math for what moves every 16 samples: about ten instructions each instead of a library call. */
static inline float fexp2(float x) {                                              /* 2^x, 3e-6 off at most */
    x = x < -40 ? -40.f : x > 40 ? 40.f : x;
    const float i = nearbyintf(x), f = x - i;
    union { int32_t i; float f; } u; u.i = ((int)i + 127) << 23;
    return u.f * (1 + f * (.69314718f + f * (.24022651f + f * (.05550411f + f * (.00961813f + f * .00133336f)))));
}
static inline float fexp(float x) { return fexp2(x * 1.4426950f); }
static inline float fpow(float x, float y) {                                      /* x in 0 .. 1 */
    if (x < 1e-6f) return 0;
    union { float f; int32_t i; } u; u.f = x;
    const int e = (u.i >> 23) - 127; u.i = (u.i & 0x7fffff) | 0x3f800000;
    const float s = (u.f - 1) / (u.f + 1), q = s * s;
    return fexp2(y * (e + 2.8853901f * s * (1 + q * (.33333333f + q * (.2f + q * .14285714f)))));
}
static inline float ftan(float x) { const float q = x * x; return x * (105 - 10 * q) / (105 - q * (45 - q)); }      /* 0 .. 1.2 */
static inline float fsin1(float ph) {                                             /* sin(2 pi ph), ph 0 .. 1 */
    const float y = 2 * (ph < .5f ? ph : ph - 1), a = 4 * y * (1 - fabsf(y)); return .225f * (a * fabsf(a) - a) + a;
}
static float lt_ln2_time(float v) { return .001f * exp2f(11.965784f * v); }   /* 1 ms .. 4 s */
static inline float knob_cut_hz(float v) { return 30.f * fexp2(9.2288187f * v); }   /* 30 Hz .. 18 kHz */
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
    case 0: return fsin1(ph);
    case 1: return 1 - 4 * fabsf(ph - .5f);
    case 2: return ph < .5f ? 1.f : -1.f;
    case 3: return 2 * ph - 1;
    default: { float x = ph < .25f ? ph * 4 : 1; return hold[0] + (hold[1] - hold[0]) * x * x * (3 - 2 * x); }
    }
}
/* one step of an envelope; ka, kd, kr = what the step leaves of the way still to go. The attack bends
 * like a charging capacitor. */
static inline float env_run(uint8_t &st, float e, float ka, float kd, float sus, float kr, float floor_) {
    switch (st) {
    case ST_ATT: e += (1.27f - e) * (1 - ka); if (e >= 1) { e = 1; st = ST_DEC; } break;
    case ST_DEC: e = sus + (e - sus) * kd; if (e - sus < 2e-4f) st = sus < 2e-4f ? (uint8_t)ST_FREE : (uint8_t)ST_SUS; break;
    case ST_SUS: e = sus; break;
    case ST_REL: e *= kr; if (e < floor_) { e = 0; st = ST_FREE; } break;
    }
    return e;
}

/* four lanes, two samples a step: one oscillator's unison copies (SAME), or four different ones */
template <bool SAME, bool MOD, bool KEEP> static void osc4(const int16_t *const *tab, I4 s, I4 f, W8 w01, W8 w23, U4 dp, uint32_t *phase, F4 l, F4 r, const F4 *m, F4 fmk, F4 *keep, F4 *al, F4 *ar, int n) {
    U4 p0 = loadu(phase), p1 = p0 + dp; const U4 dp2 = dp + dp;
    const int16_t *const one[4] = { *tab, *tab, *tab, *tab }, *const *const at = SAME ? one : tab;
    int i = 0;
    for (; i + 1 < n; i += 2) {
        MCA_BEGIN("osc_x2");
        const F4 x = fetch(at, MOD ? p0 + cycles(m[i] * fmk) : p0, s, f, w01, w23), u = fetch(at, MOD ? p1 + cycles(m[i + 1] * fmk) : p1, s, f, w01, w23);
        if (KEEP) { keep[i] = x; keep[i + 1] = u; }
        al[i] = mla(al[i], x, l); ar[i] = mla(ar[i], x, r); al[i + 1] = mla(al[i + 1], u, l); ar[i + 1] = mla(ar[i + 1], u, r);
        p0 = p0 + dp2; p1 = p1 + dp2;
        MCA_END;
    }
    if (i < n) {
        const F4 x = fetch(at, MOD ? p0 + cycles(m[i] * fmk) : p0, s, f, w01, w23);
        if (KEEP) keep[i] = x;
        al[i] = mla(al[i], x, l); ar[i] = mla(ar[i], x, r); p0 = p1;
    }
    storeu(phase, p0);
}
static inline int level_of(uint8_t &lev, float hz) {                                 /* lt_level, from where it was */
    int l = lev; const float lim = .62f * lt_rate;
    while (l > 0 && lt_harm[l - 1] * hz <= lim) l--;
    while (l < LT_LEVELS - 1 && lt_harm[l] * hz > lim) l++;
    lev = (uint8_t)l; return l;
}
alignas(16) static const float SUBLANE[4] = { 1, 0, 0, 0 };
struct Read { const int16_t *tab; int bits; int16_t w[2]; float gain; };                /* a table between two frames: their weights add up to 1, the rest is the gain */
static inline Read read_at(int t, int lev, float pos) {
    float x = pos * (LT_FRAMES - 1); int fr = (int)x; if (fr > LT_FRAMES - 2) fr = LT_FRAMES - 2; x -= fr;
    const float a = (1 - x) * lt_gain[t][fr], sum = a + x * lt_gain[t][fr + 1]; const int w = (int)(a / sum * 32767 + .5f);
    return { lt_row(t, lev, fr), lt_bits[lev], { (int16_t)w, (int16_t)(32767 - w) }, sum * (1.f / 1073741824.f) };
}
static inline void weigh(int16_t *w, const Read &r) { w[0] = w[2] = r.w[0]; w[1] = w[3] = r.w[1]; }

/* the oscillators of one voice, samples off .. n of this block, into x: left at x[0], right at x[1], 8 apart */
static void render_osc(Voice &v, const Chan &c, float semi, float p1, float p2, float fm, int off, int n, float *x) {
    const float hz = 440.f * fexp2((semi - 69) * (1 / 12.f)), k = hz * (4294967296.f / lt_rate);
    F4 al[CTL], ar[CTL], mod[2][CTL];
    const int len = n - off, fmon = c.fm && c.t1 && c.t2;
    for (int i = 0; i < len; i++) al[i] = ar[i] = f4(0);
    Read r1 = { nullptr, 9, { 0, 0 }, 0 }, r2 = r1;
    if (c.t1) r1 = read_at(c.t1, level_of(v.lev[0], hz * c.rel1[c.uni - 1] * (fmon ? 1 + fm * 4 : 1)), p1);
    if (c.t2) r2 = read_at(c.t2, level_of(v.lev[1], hz * c.rel2[c.uni - 1]), p2);
    const F4 fmk = f4(fm * 1.4f * r2.gain), no = f4(0);
    alignas(16) int16_t w[16];
    if (fmon) {                                                                    /* oscillator 2 first: its lanes bend the same lanes of 1 */
        const F4 kk = f4(k);
        const int regs = (c.uni + 3) / 4;
        auto go = [&](const Read &r, const float *rel, const float *gl, const float *gr, uint32_t *ph, bool second) {
            const I4 sh = i4(r.bits - 32), fs = i4(r.bits); const F4 gain = f4(r.gain); weigh(w, r); weigh(w + 4, r); const W8 k01 = weights(w);
            for (int g = 0; g < regs; g++) {
                const U4 dp = to_phase(load(rel + 4 * g) * kk);
                const F4 l = load(gl + 4 * g) * gain, q = load(gr + 4 * g) * gain;
                if (second) osc4<true, false, true>(&r.tab, sh, fs, k01, k01, dp, ph + 4 * g, l, q, nullptr, no, mod[g], al, ar, len);
                else osc4<true, true, false>(&r.tab, sh, fs, k01, k01, dp, ph + 4 * g, l, q, mod[g], fmk, nullptr, al, ar, len);
            }
        };
        go(r2, c.rel2, c.gl2, c.gr2, v.ph + UNI, true);
        go(r1, c.rel1, c.gl1, c.gr1, v.ph, false);
        if (c.sub > 0) {
            const Read r = read_at(1, LT_LEVELS - 1, 0);
            const F4 a = load(SUBLANE) * f4(c.sub * r.gain); weigh(w, r); weigh(w + 4, r); const W8 k01 = weights(w);
            osc4<true, false, false>(&r.tab, i4(r.bits - 32), i4(r.bits), k01, k01, to_phase(f4(k * .5f)), v.ph + 2 * UNI, a, a, nullptr, no, nullptr, al, ar, len);
        }
    } else {                                                                        /* all lanes side by side, whatever they read: no register half empty */
        alignas(16) float rel[LANES], gl[LANES], gr[LANES]; alignas(16) uint32_t ph[LANES]; alignas(16) int32_t sh[LANES], fs[LANES]; alignas(16) int16_t k01[LANES][4];
        const int16_t *tab[LANES]; int slot[LANES], lanes = 0;
        auto add = [&](int home, const Read &r, const float *rl, const float *l, const float *q, int many) {
            for (int e = lanes + many, i = 0; lanes < e; lanes++, i++) {
                tab[lanes] = r.tab; sh[lanes] = r.bits - 32; fs[lanes] = r.bits; weigh(k01[lanes], r);
                rel[lanes] = rl[i]; gl[lanes] = l[i] * r.gain; gr[lanes] = q[i] * r.gain; slot[lanes] = home + i; ph[lanes] = v.ph[home + i];
            }
        };
        if (c.t1) add(0, r1, c.rel1, c.gl1, c.gr1, c.uni);
        if (c.t2) add(UNI, r2, c.rel2, c.gl2, c.gr2, c.uni);
        if (c.sub > 0) { static const float HALF = .5f; add(2 * UNI, read_at(1, LT_LEVELS - 1, 0), &HALF, &c.sub, &c.sub, 1); }
        const int used = lanes; const float zero = 0;
        while (lanes & 3) { const Read q = read_at(1, LT_LEVELS - 1, 0); add(LANES - 1, q, &zero, &zero, &zero, 1); }
        const F4 kk = f4(k);
        for (int b = 0; b < used; b += 4)
            osc4<false, false, false>(tab + b, loadi(sh + b), loadi(fs + b), weights(k01[b]), weights(k01[b + 2]), to_phase(load(rel + b) * kk), ph + b, load(gl + b), load(gr + b), nullptr, no, nullptr, al, ar, len);
        for (int i = 0; i < used; i++) v.ph[slot[i]] = ph[i];
    }
    x += 8 * off;
    for (int i = 0; i < len; i++) store_sums(x + 8 * i, al[i], ar[i]);
    if (c.noise > 0) for (int i = 0; i < len; i++) { x[8 * i] += rnd(&v.rng) * c.noise; x[8 * i + 1] += rnd(&v.rng) * c.noise; }
}

/* Drive, ladder and gain for four stereo voices, n samples. x: 8 lanes per sample (L R per voice).
 * KA .. KD: the halfband's allpass coefficients (../notes: 60 dB, flat to 20 kHz). */
struct Coef { alignas(16) float G[8], dG[8], inv[8], dinv[8], kS[8], dkS[8], pre[8], amp[8], damp[8], mix[5][8]; };
static const float KA = .1207321f, KB = .3903622f, KC = .6632020f, KD = .8907868f;
static void pass_up(const float *x, float *w, float z[16][8], const Coef &c, int n) {
    const F8 ka = f8(KA), kb = f8(KB), kc = f8(KC), kd = f8(KD), pre = load8(c.pre);
    F8 a0 = load8(z[4]), a1 = load8(z[5]), a2 = load8(z[6]), b1 = load8(z[8]), b2 = load8(z[9]);
    for (int i = 0; i < n; i++, x += 8, w += 16) {
        MCA_BEGIN("up");
        const F8 in = load8(x) * pre, p = mla(a0, in - a1, ka), q = mla(a0, in - b1, kb);
        const F8 e = mla(a1, p - a2, kc), o = mla(b1, q - b2, kd);
        a0 = in; a1 = p; a2 = e; b1 = q; b2 = o;
        store8(w, e); store8(w + 8, o);
        MCA_END;
    }
    store8(z[4], a0); store8(z[5], a1); store8(z[6], a2); store8(z[7], a0); store8(z[8], b1); store8(z[9], b2);
}
/* The four stages y(k) = s(k) (1 - G) + G y(k - 1), s(k) = 2 y(k) - s(k), solved together: c(k) is what the
 * states alone give, G^k u what the input adds. Written stage by stage each one waits for the one before
 * (100 cycles on an A35); like this only the feedback has to be waited for. */
template <bool LP24> static void pass_ladder(float *w, float z[16][8], const Coef &c, int n) {
    F8 s1 = load8(z[0]), s2 = load8(z[1]), s3 = load8(z[2]), s4 = load8(z[3]), G = load8(c.G), inv = load8(c.inv), kS = load8(c.kS);
    const F4 k15 = f4(1.5f), n15 = f4(-1.5f), k427 = f4(4.f / 27); const F8 one = f8(1);
    for (int i = 0; i < n; i++, w += 16) {
        MCA_BEGIN("ladder_x2");
        G = G + load8(c.dG); inv = inv + load8(c.dinv); kS = kS + load8(c.dkS);
        const F8 G2 = G * G, H = one - G, G3 = G2 * G, G4 = G2 * G2;
        for (int h = 0; h < 2; h++) {
            const F8 c1 = s1 * H, r2 = s2 * H, r3 = s3 * H, r4 = s4 * H, in = load8(w + 8 * h) * inv;
            const F8 c2 = mla(r2, c1, G), t = mla(r4, r3, G), c3 = mla(r3, c2, G), c4 = mla(t, c2, G2);
            F8 u = mls(in, kS, c4);
            u = { clip(u.a, n15, k15), clip(u.b, n15, k15) };
            const F8 q = u * u, v = { u.a * k427, u.b * k427 }; u = mls(u, v, q);
            const F8 y1 = mla(c1, u, G), y2 = mla(c2, u, G2), y3 = mla(c3, u, G3), y4 = mla(c4, u, G4);
            s1 = (y1 - s1) + y1; s2 = (y2 - s2) + y2; s3 = (y3 - s3) + y3; s4 = (y4 - s4) + y4;
            store8(w + 8 * h, LP24 ? y4 : mla(mla(mla(mla(u * load8(c.mix[0]), y1, load8(c.mix[1])), y2, load8(c.mix[2])), y3, load8(c.mix[3])), y4, load8(c.mix[4])));
        }
        MCA_END;
    }
    store8(z[0], s1); store8(z[1], s2); store8(z[2], s3); store8(z[3], s4);
}
static void pass_down(const float *w, float *const out[4], float z[16][8], const Coef &c, int n) {
    const F8 ka = f8(KA), kb = f8(KB), kc = f8(KC), kd = f8(KD), damp = load8(c.damp);
    F8 c0 = load8(z[10]), c1 = load8(z[11]), c2 = load8(z[12]), d0 = load8(z[13]), d1 = load8(z[14]), d2 = load8(z[15]), amp = load8(c.amp);
    float *o0 = out[0], *o1 = out[1], *o2 = out[2], *o3 = out[3];
    for (int i = 0; i < n; i++, w += 16) {
        MCA_BEGIN("down");
        const F8 first = load8(w), second = load8(w + 8), p = mla(c0, second - c1, ka), q = mla(d0, first - d1, kb);
        const F8 e = mla(c1, p - c2, kc), o = mla(d1, q - d2, kd);
        c0 = second; d0 = first; c1 = p; c2 = e; d1 = q; d2 = o;
        amp = amp + damp;                                                           /* half of it: the two phases add up */
        const F8 y = (e + o) * amp;
        store_pairs(o0 + 2 * i, o1 + 2 * i, y.a); store_pairs(o2 + 2 * i, o3 + 2 * i, y.b);
        MCA_END;
    }
    store8(z[10], c0); store8(z[11], c1); store8(z[12], c2); store8(z[13], d0); store8(z[14], d1); store8(z[15], d2);
}
