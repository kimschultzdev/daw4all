/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* render.h -- one LITE channel for one segment (part of lite.cpp) */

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
    v.env = env_run(v.st, v.env, dt, c.att, c.dec, c.sus, c.rel, 1e-4f);
    if (c.fst_on) { v.fe = env_run(v.fst, v.fe, dt, c.fatt, c.fdec, c.fsus, c.frel, 1e-5f); if (!v.fst) v.fst = ST_SUS; }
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
    if (v.semi != v.to) { v.semi += (v.to - v.semi) * (1 - expf(-dt / c.glide)); if (fabsf(v.semi - v.to) < .002f) v.semi = v.to; }
    const float semi = v.semi + v.tune + m[D_PITCH] * fabsf(m[D_PITCH]) * 12 + c.penv * v.fe;
    const float pe = c.posenv * v.fe, fmk = c.fst_on ? .15f + .85f * v.fe : 1;                    /* FM dies away with the filter envelope, like a struck tine */
    alignas(16) float L[CTL] = { 0 }, R[CTL] = { 0 };
    render_osc(v, c, semi, clamp01(c.pos1 + m[D_POS] * .5f + pe), clamp01(c.pos2 + m[D_POS] * .5f + pe), c.fm ? clamp01(c.fmamt * fmk + m[D_FM] * .5f) : 0, off, n, L, R);
    for (int i = 0; i < n; i++) { x[8 * i + 2 * q] = L[i]; x[8 * i + 2 * q + 1] = R[i]; }
    /* filter: 24 dB ladder, coefficients at the end of this block */
    const float fe = c.curve == 1 ? v.fe : powf(v.fe > 0 ? v.fe : 0, c.curve > .1f ? c.curve : .1f);
    float hz = knob_cut_hz(clamp01(c.cut + c.envamt * fe + c.velf * (v.vel - .75f)) + v.warm) * exp2f(c.key * (v.semi - 60) / 12 + m[D_FILTER] * 3);
    if (c.cut > .95f) hz *= 1 + 16 * (c.cut - .95f);                       /* CUTOFF at the end of its travel: out of the way */
    const float top = lt_rate * .72f;
    hz = hz > top ? top : hz < 16 ? 16 : hz;
    const float g = tanf((float)M_PI * hz / (2 * lt_rate));
    const float G = g / (1 + g), G2 = G * G, inv = 1 / (1 + c.res * G2 * G2), kS = c.res * (1 - G);
    const float pan = m[D_PAN] < -1 ? -1 : m[D_PAN] > 1 ? 1 : m[D_PAN], lev = 1 + m[D_LEVEL] < 0 ? 0 : 1 + m[D_LEVEL];
    const float amp = (1 - c.depth * (1 - v.env)) * (v.st ? 1 : 0) * v.kill * lev * v.vel * (.35f + .65f * v.vel) * 1.35f * c.post / (1 + .3f * c.res) * (1 + .3f * c.res);
    const float al = amp * (pan > 0 ? 1 - pan : 1), ar = amp * (pan < 0 ? 1 + pan : 1), one = 1.f / n;
    if (v.fresh) { v.fresh = 0; v.G = G; v.inv = inv; v.kS = kS; v.al = v.ar = 0; }
    for (int s = 0; s < 2; s++) {
        const int i = 2 * q + s;
        co.G[i] = v.G; co.dG[i] = (G - v.G) * one; co.inv[i] = v.inv; co.dinv[i] = (inv - v.inv) * one; co.kS[i] = v.kS; co.dkS[i] = (kS - v.kS) * one;
        co.pre[i] = c.pre * (1 + .3f * c.res);
        co.amp[i] = s ? v.ar : v.al; co.damp[i] = ((s ? ar : al) - co.amp[i]) * one;
        for (int k = 0; k < 5; k++) co.mix[k][i] = c.mix[k];
    }
    v.G = G; v.inv = inv; v.kS = kS; v.al = al; v.ar = ar;
    return 1;
}

int lite_render(int t, float *l, float *r, int n, const float *p, double bpm) {
    Voice *mine[sizeof V / sizeof *V]; int have = 0;
    for (Voice &v : V) if (v.st && v.track == t) mine[have++] = &v;
    Chorus &ch = CH[t];
    if (!have && ch.tail <= 0) return 0;
    Chan c;
    read_chan(c, p, bpm);
    alignas(16) float x[8 * CTL], z[16][8];
    F4 out[CTL];
    for (int at = 0; at < n; at += CTL) {
        const int m = n - at < CTL ? n - at : CTL; int live = 0;
        for (int i = 0; i < m; i++) out[i] = f4(0);
        for (int next = 0; next < have; ) {
            Coef co; Voice *who[4]; int q = 0;
            memset(&co, 0, sizeof co); memset(x, 0, sizeof x);
            while (q < 4 && next < have) { Voice *v = mine[next++]; if (v->st && voice_block(*v, c, m, q, co, x)) who[q++] = v; }
            if (!q) continue;
            live = 1;
            for (int s = 0; s < 16; s++) for (int k = 0; k < 8; k++) z[s][k] = k < 2 * q ? who[k / 2]->z[k & 1][s] : 0;
            render_filter(x, z, co, m, out);
            for (int s = 0; s < 16; s++) for (int k = 0; k < 2 * q; k++) who[k / 2]->z[k & 1][s] = z[s][k];
        }
        if (!live && ch.tail <= 0) continue;                 /* notes that are still to come do not start the chorus */
        alignas(16) float y[CTL][4];
        for (int i = 0; i < m; i++) { store(y[i], out[i]); y[i][0] += y[i][2]; y[i][1] += y[i][3]; }
        /* CHORUS: two taps swept in opposite directions, left and right, like the string machines */
        if (c.chorus > .004f || ch.tail > 0) {
            const float wet = c.chorus * .75f, dry = 1 - .2f * c.chorus, k = lt_rate * .001f, inc = .62f / lt_rate;
            for (int i = 0; i < m; i++) {
                const float mid = (y[i][0] + y[i][1]) * .5f;
                ch.low += (mid - ch.low) * .025f; ch.buf[ch.w & 2047] = mid - ch.low;      /* 180 Hz: the bass stays in the middle */
                ch.ph += inc; if (ch.ph >= 1) ch.ph -= 1;
                const float tri = 1 - 4 * fabsf(ch.ph - .5f), a = tri * (1.5f - .5f * tri * tri);
                for (int s = 0; s < 2; s++) {
                    const float d = (4.2f + (s ? -1.9f : 1.9f) * a) * k; const int di = (int)d; const float f = d - di;
                    const float u = ch.buf[(ch.w - di) & 2047], w = ch.buf[(ch.w - di - 1) & 2047];
                    y[i][s] = y[i][s] * dry + (u + (w - u) * f) * wet;
                }
                ch.w++;
            }
            ch.tail = live && c.chorus > .004f ? (int)(.012f * lt_rate) : ch.tail - m;
        }
        const float hp = 1 - 62.8f / lt_rate;                              /* 10 Hz: FM can leave an offset */
        for (int i = 0; i < m; i++) {
            const float a = y[i][0] - ch.hp[0], b = y[i][1] - ch.hp[1];
            l[at + i] += a; r[at + i] += b;
            ch.hp[0] += a * (1 - hp); ch.hp[1] += b * (1 - hp);
        }
    }
    return 1;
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
