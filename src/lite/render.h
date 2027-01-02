/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* render.h -- one segment of every LITE channel (part of lite.cpp).
 *
 * lite_begin lines up the voices of all channels and packs them into groups of four, lite_group renders
 * one group (any thread, any order) and lite_end adds a channel's voices up and runs its chorus. A group
 * costs the same however full it is, so packing across channels is what makes eight thin channels cheap;
 * equal jobs are also what keeps several cores equally busy. */

/* Envelopes, LFOs, pitch and filter of one voice for the next n samples, then its oscillators.
 * Lane pair q of the filter group gets the settings. Returns 0 when there is nothing to hear yet. */
static int voice_block(Voice &v, const Chan &c, int n, int q, Coef &co, float *x) {
    int off = 0;
    if (v.delay > 0) {
        if (v.delay >= n) { v.delay -= n; return 0; }
        off = v.delay; v.delay = 0;
    }
    if (v.gate >= 0 && v.st != ST_REL) {
        if (v.gate <= n / 2) { v.st = v.fst = ST_REL; v.gate = 0; }
        else { v.gate -= n - off; if (v.gate < 0) v.gate = 0; }      /* below 0 would mean: held */
    }
    const float dt = (n - off) / lt_rate;
    float e[6];
    if (n - off == CTL) memcpy(e, c.e16, sizeof e);
    else { const float k[6] = { c.att, c.dec, c.rel, c.fatt, c.fdec, c.frel }; for (int i = 0; i < 6; i++) e[i] = fexp(-dt * k[i]); }
    v.env = env_run(v.st, v.env, e[0], e[1], c.sus, e[2], 1e-4f);
    if (c.fst_on) { v.fe = env_run(v.fst, v.fe, e[3], e[4], c.fsus, e[5], 1e-5f); if (!v.fst) v.fst = ST_SUS; }
    else v.fe = v.env;
    if (v.dying) { v.kill -= dt * (v.dying == 2 ? 250.f : 160.f); if (v.kill <= 0) { v.kill = 0; v.st = ST_FREE; } }
    float m[LITE_DESTS] = { 0 };
    for (int k = 0; k < 2; k++) {
        v.lfo[k] += c.linc[k] * dt;
        if (v.lfo[k] >= 1) { v.lfo[k] -= (int)v.lfo[k]; v.hold[k][0] = v.hold[k][1]; v.hold[k][1] = rnd(&v.rng); }
        if (c.lamt[k] <= 0) continue;
        const float y = lfo_at(c.shape[k], v.lfo[k], v.hold[k]);
        m[c.dest[k]] += c.dest[k] == D_LEVEL ? (y - 1) * .5f * c.lamt[k] : y * c.lamt[k];      /* LEVEL only goes down */
    }
    if (v.semi != v.to) { v.semi += (v.to - v.semi) * (1 - fexp(-dt / c.glide)); if (fabsf(v.semi - v.to) < .002f) v.semi = v.to; }
    const float semi = v.semi + v.tune + m[D_PITCH] * fabsf(m[D_PITCH]) * 12 + c.penv * v.fe;
    const float pe = c.posenv * v.fe, fmk = c.fst_on ? .15f + .85f * v.fe : 1;                    /* FM dies away with the filter envelope, like a struck tine */
    render_osc(v, c, semi, clamp01(c.pos1 + m[D_POS] * .5f + pe), clamp01(c.pos2 + m[D_POS] * .5f + pe), c.fm ? clamp01(c.fmamt * fmk + m[D_FM] * .5f) : 0, off, n, x + 2 * q);
    /* filter: 24 dB ladder, coefficients at the end of this block */
    const float fe = c.curve == 1 ? v.fe : fpow(v.fe, c.curve > .1f ? c.curve : .1f);
    float hz = knob_cut_hz(clamp01(c.cut + c.envamt * fe + c.velf * (v.vel - .75f)) + v.warm) * fexp2(c.key * (v.semi - 60) / 12 + m[D_FILTER] * 3);
    if (v.accent > 0) {
        hz *= 1 + 2 * v.accent;
        v.accent *= 1 - 15 * dt;
        if (v.accent < .001f) v.accent = 0;
    }
    if (c.cut > .95f) hz *= 1 + 16 * (c.cut - .95f);                       /* CUTOFF at the end of its travel: out of the way */
    const float top = lt_rate * .72f;
    hz = hz > top ? top : hz < 16 ? 16 : hz;
    const float g = ftan((float)M_PI * hz / (2 * lt_rate));
    const float G = g / (1 + g), G2 = G * G, inv = 1 / (1 + c.res * G2 * G2), kS = c.res * inv;
    const float pan = m[D_PAN] < -1 ? -1 : m[D_PAN] > 1 ? 1 : m[D_PAN], lev = 1 + m[D_LEVEL] < 0 ? 0 : 1 + m[D_LEVEL];
    const float amp = (1 - c.depth * (1 - v.env)) * (v.st ? 1 : 0) * v.kill * lev * v.vel * (.35f + .65f * v.vel) * 1.35f * c.post;
    const float al = amp * (pan > 0 ? 1 - pan : 1), ar = amp * (pan < 0 ? 1 + pan : 1), one = 1.f / n;
    if (v.fresh) { v.fresh = 0; v.G = G; v.inv = inv; v.kS = kS; v.al = v.ar = 0; }
    for (int s = 0; s < 2; s++) {
        const int i = 2 * q + s;
        co.G[i] = v.G; co.dG[i] = (G - v.G) * one; co.inv[i] = v.inv; co.dinv[i] = (inv - v.inv) * one; co.kS[i] = v.kS; co.dkS[i] = (kS - v.kS) * one;
        co.pre[i] = c.pre * (1 + .3f * c.res);
        const float from = s ? v.ar : v.al; co.amp[i] = from * .5f; co.damp[i] = ((s ? ar : al) - from) * .5f * one;
    }
    v.G = G; v.inv = inv; v.kS = kS; v.al = al; v.ar = ar;
    return 1;
}

static const int SEG = 128, MAXV = sizeof V / sizeof *V;
static struct {
    int     n, voices, first[MAX_TRACKS], count[MAX_TRACKS], here[MAX_TRACKS];
    Voice  *v[MAXV];
    uint8_t live[MAXV];                                                    /* in which of the segment's blocks of 16 it sounded, one bit each */
} S;
static Chan CHAN[MAX_TRACKS];
static struct Seen { float p[NPARAMS]; double bpm; int ok; } SEEN[MAX_TRACKS];        /* what CHAN was worked out from */
static void lite_forget(void) { for (Seen &o : SEEN) o.ok = 0; }
alignas(64) static float VOUT[MAXV][2 * SEG];

/* what the knobs of a channel mean now, unless nothing moved since the last segment */
static void settings(int t, const float *p, double bpm) {
    Seen &o = SEEN[t];
    if (o.ok && o.bpm == bpm && !memcmp(o.p, p, sizeof o.p)) return;
    memcpy(o.p, p, sizeof o.p); o.bpm = bpm; o.ok = 1; read_chan(CHAN[t], p, bpm);
}
int lite_begin(int tracks, const float (*p)[NPARAMS], int n, double bpm) {
    S.n = n; S.voices = 0;
    memset(S.count, 0, sizeof S.count);
    Voice *all[MAXV]; int have = 0;
    for (int i = 0; i < g_top; i++) {                                      /* a note that comes after this segment only waits */
        Voice &v = V[i];
        if (!v.st || v.track >= tracks) continue;
        if (v.delay >= n) { v.delay -= n; continue; }
        all[have++] = &v; S.count[v.track]++;
    }
    int at[MAX_TRACKS];
    for (int t = 0; t < tracks; t++) {                                      /* channel by channel, so a channel's voices mostly share a group */
        at[t] = S.first[t] = S.voices; S.voices += S.count[t];
        if (S.count[t] || CH[t].tail > 0) settings(t, p[t], bpm);
    }
    for (int i = 0; i < have; i++) S.v[at[all[i]->track]++] = all[i];
    while (g_top > 0 && !V[g_top - 1].st) g_top--;
    return (S.voices + 3) / 4;
}
void lite_group(int g) {
    const int first = 4 * g, have = S.voices - first < 4 ? S.voices - first : 4, n = S.n;
    static thread_local float idle[2 * SEG];
    alignas(16) float x[8 * CTL], w[16 * CTL], z[16][8] = { { 0 } };
    float *out[4]; bool lp24 = true;
    Coef co;
    for (int k = 0; k < 5; k++) for (int i = 0; i < 8; i++) co.mix[k][i] = 0;
    for (int q = 0; q < 4; q++) {
        out[q] = q < have ? VOUT[first + q] : idle;
        if (q >= have) continue;
        const Voice &v = *S.v[first + q]; const Chan &c = CHAN[v.track];
        lp24 &= c.lp24 != 0; S.live[first + q] = 0;
        for (int k = 0; k < 5; k++) co.mix[k][2 * q] = co.mix[k][2 * q + 1] = c.mix[k];
        for (int s = 0; s < 16; s++) { z[s][2 * q] = v.z[s][0]; z[s][2 * q + 1] = v.z[s][1]; }
    }
    for (int at = 0; at < n; at += CTL) {
        const int m = n - at < CTL ? n - at : CTL; int any = 0;
        memset(&co, 0, offsetof(Coef, mix)); memset(x, 0, sizeof x);
        for (int q = 0; q < have; q++) {
            Voice &v = *S.v[first + q];
            if (v.st && voice_block(v, CHAN[v.track], m, q, co, x)) { any = 1; S.live[first + q] |= (uint8_t)(1u << (at / CTL)); }
        }
        float *o[4]; for (int q = 0; q < 4; q++) o[q] = out[q] + 2 * at;
        if (!any) { for (int q = 0; q < have; q++) memset(o[q], 0, sizeof(float) * 2 * m); continue; }
        pass_up(x, w, z, co, m);
        if (lp24) pass_ladder<true>(w, z, co, m); else pass_ladder<false>(w, z, co, m);
        pass_down(w, o, z, co, m);
    }
    for (int q = 0; q < have; q++) { Voice &v = *S.v[first + q]; for (int s = 0; s < 16; s++) { v.z[s][0] = z[s][2 * q]; v.z[s][1] = z[s][2 * q + 1]; } }
}
/* two taps swept in opposite directions, left and right, like the string machines */
static void chorus(Chorus &ch, float *y, int n, float amount) {
    const float wet = amount * .75f, dry = 1 - .2f * amount, k = lt_rate * .001f, inc = .62f / lt_rate;
    float low = ch.low, ph = ch.ph; int w = ch.w; float *const buf = ch.buf;
    for (int i = 0; i < n; i++) {
        const float mid = (y[2 * i] + y[2 * i + 1]) * .5f;
        low += (mid - low) * .025f; buf[w & 2047] = mid - low;                 /* 180 Hz: the bass stays in the middle */
        ph += inc; if (ph >= 1) ph -= 1;
        const float tri = 1 - 4 * fabsf(ph - .5f), a = tri * (1.5f - .5f * tri * tri) * 1.9f;
        const float d0 = (4.2f + a) * k, d1 = (4.2f - a) * k; const int i0 = (int)d0, i1 = (int)d1; const float f0 = d0 - i0, f1 = d1 - i1;
        const float u0 = buf[(w - i0) & 2047], v0 = buf[(w - i0 - 1) & 2047], u1 = buf[(w - i1) & 2047], v1 = buf[(w - i1 - 1) & 2047];
        y[2 * i] = y[2 * i] * dry + (u0 + (v0 - u0) * f0) * wet;
        y[2 * i + 1] = y[2 * i + 1] * dry + (u1 + (v1 - u1) * f1) * wet;
        w++;
    }
    ch.low = low; ch.ph = ph; ch.w = w;
}
/* adds channel t to l and r; 0 = it had nothing */
int lite_end(int t, float *l, float *r) {
    Chorus &ch = CH[t]; const int n = S.n;
    if (!S.count[t] && ch.tail <= 0) return 0;
    alignas(16) float y[2 * SEG]; unsigned live = 0;
    for (int q = S.first[t], e = q + S.count[t]; q < e; q++) {
        if (!S.live[q]) continue;
        const float *o = VOUT[q];
        if (!live) memcpy(y, o, sizeof(float) * 2 * n); else for (int i = 0; i < 2 * n; i++) y[i] += o[i];
        live |= S.live[q];
    }
    if (!live) { if (ch.tail <= 0) return S.count[t] > 0; memset(y, 0, sizeof(float) * 2 * n); }
    const Chan &c = CHAN[t];
    const float k = 62.8f / lt_rate; float a = ch.hp[0], b = ch.hp[1];          /* 10 Hz: FM can leave an offset */
    for (int at = 0; at < n; at += CTL, live >>= 1) {                             /* in the voices' steps, so segments of any length sound the same */
        const int m = n - at < CTL ? n - at : CTL;
        if (!(live & 1) && ch.tail <= 0) continue;                               /* notes that are still to come do not start the chorus */
        float *const z = y + 2 * at;
        if (c.chorus > .004f || ch.tail > 0) {
            chorus(ch, z, m, c.chorus);
            ch.tail = (live & 1) && c.chorus > .004f ? (int)(.012f * lt_rate) : ch.tail - m;
        }
        for (int i = 0; i < m; i++) {
            const float x0 = z[2 * i] - a, x1 = z[2 * i + 1] - b;
            l[at + i] += x0; r[at + i] += x1; a += x0 * k; b += x1 * k;
        }
    }
    ch.hp[0] = a; ch.hp[1] = b;
    return 1;
}
/* one channel by itself */
int lite_render(int t, float *l, float *r, int n, const float *p, double bpm) {
    S.n = n; S.voices = S.first[t] = 0;
    for (int i = 0; i < g_top; i++) if (V[i].st && V[i].track == t) { if (V[i].delay >= n) V[i].delay -= n; else S.v[S.voices++] = &V[i]; }
    S.count[t] = S.voices; settings(t, p, bpm);
    for (int g = 0; g < (S.voices + 3) / 4; g++) lite_group(g);
    return lite_end(t, l, r);
}

/* ---- for the screen ---- */
void lite_wave_shape(int t, float pos, float *out, int n) {
    if (!out || n <= 0) return;
    if (t <= 0 || t >= LITE_TABLES || !lt_mem) { memset(out, 0, sizeof(float) * n); return; }
    float x = clamp01(pos) * (LT_FRAMES - 1), top = 1e-6f; int f = (int)x; if (f > LT_FRAMES - 2) f = LT_FRAMES - 2; x -= f;
    const int lev = 5, size = 1 << lt_bits[lev]; const int16_t *row = lt_row(t, lev, f);
    for (int i = 0; i < n; i++) {
        const int k = (int)((float)i / n * size);
        out[i] = row[2 * k] * (1 - x) * lt_gain[t][f] + row[2 * k + 1] * x * lt_gain[t][f + 1];
        if (fabsf(out[i]) > top) top = fabsf(out[i]);
    }
    for (int i = 0; i < n; i++) out[i] /= top;
}
/* the ladder's response at hz, from its poles in the s plane */
float lite_filter_gain(int type, float fc, float res, float hz) {
    const float w = hz / (fc < 16 ? 16 : fc), k = clamp01(res) * (1.6f + 2.5f * clamp01(res)), *m = FMIX[type >= 0 && type < LITE_FILTERS ? type : 0];
    float pr[5], pi[5]; pr[0] = 1; pi[0] = 0;                               /* (1 / (1 + jw))^n */
    const float d = 1 / (1 + w * w);
    for (int i = 1; i < 5; i++) { pr[i] = (pr[i - 1] + pi[i - 1] * w) * d; pi[i] = (pi[i - 1] - pr[i - 1] * w) * d; }
    float nr = 0, ni = 0;
    for (int i = 0; i < 5; i++) { nr += m[i] * pr[i]; ni += m[i] * pi[i]; }
    const float a = 1 + k * pr[4], b = k * pi[4];
    return sqrtf((nr * nr + ni * ni) / (a * a + b * b + 1e-9f)) * (1 + .3f * k);
}
