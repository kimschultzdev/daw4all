/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* live.c -- the stick effects on the whole mix (see live.h). Nothing is calculated for an effect
 * nobody is pushing, and every amount glides, so a flicked stick does not click. */
#include "live.h"
#include "song.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

const char *const LIVE_NAME[NLIVE] = { "OFF", "CHANNEL", "HIGH-PASS", "LOW-PASS", "BAND-PASS", "TO FX A", "TO FX B", "BEAT REPEAT", "GATE", "BIT CRUSH", "TAPE STOP", "NOISE SWEEP", "VOLUME CUT" };
const char *const LIVE_ABOUT[NLIVE] = { "This direction does nothing", "Turns a setting of the selected channel", "Takes the bass away", "Takes the treble away", "Leaves the middle: a telephone",
    "Throws the mix into the effect on FX A", "Throws the mix into the effect on FX B", "Repeats what just played", "Chops the mix in time", "Fewer bits, lower sample rate", "Slows the mix down to a halt", "Filtered noise that rises with the stick", "Turns the mix down" };
const char *const LIVE_SETTING[NLIVE] = { "", "SETTING", "RESONANCE", "RESONANCE", "RESONANCE", "LEVEL", "LEVEL", "LENGTH", "RATE", "DEPTH", "TIME", "LEVEL", "DEPTH" };
static const float NOTE[8] = { 2, 1, .75f, .5f, 1 / 3.f, .25f, 1 / 6.f, .125f };            /* beats */
static const char *const NOTE_NAME[8] = { "1/2", "1/4", "1/8 D", "1/8", "1/8 T", "1/16", "1/16 T", "1/32" };
static const float STOPT[4] = { 1, 2, 4, 8 };
static const char *const STOP_NAME[4] = { "1/4", "1/2", "1 BAR", "2 BARS" };
int live_default_setting(int t) {
    static const uint8_t D[NLIVE] = { 0, 0, 56, 56, 70, 127, 127, 3 * 16 + 8, 5 * 16 + 8, 90, 1 * 32 + 16, 80, 127 };
    return D[(unsigned)t < NLIVE ? t : 0];
}
int live_setting_step(int t) { return t == LIVE_REPEAT || t == LIVE_GATE ? 16 : t == LIVE_STOP ? 32 : 8; }
const char *live_setting_text(int t, int v, char *b, int n) {
    if (t == LIVE_REPEAT || t == LIVE_GATE) return NOTE_NAME[v / 16 & 7];
    if (t == LIVE_STOP) return STOP_NAME[v / 32 & 3];
    snprintf(b, n, "%d%%", v * 100 / 127); return b;
}
void live_defaults(uint8_t type[LIVE_SLOTS], uint8_t set[LIVE_SLOTS]) {
    static const uint8_t T[LIVE_SLOTS] = { LIVE_CHANNEL, LIVE_CHANNEL, LIVE_CHANNEL, LIVE_CHANNEL, LIVE_REPEAT, LIVE_FXA, LIVE_HPF, LIVE_LPF };
    for (int i = 0; i < LIVE_SLOTS; i++) { type[i] = T[i]; set[i] = (uint8_t)live_default_setting(T[i]); }
}

/* stick positions (x, y up; -1..1) -> the amount of every effect; slots before `from` are left out */
/* the left stick on PERFORM still turns the channel's settings in the directions that say CHANNEL */
float live_channel_axis(const uint8_t type[LIVE_SLOTS], int axis, float v) { return type[axis ? (v > 0 ? 2 : 3) : (v > 0 ? 1 : 0)] == LIVE_CHANNEL ? v : 0; }
void live_collect(LiveMix *m, const uint8_t type[LIVE_SLOTS], const uint8_t set[LIVE_SLOTS], const float stick[4], int from) {
    for (int i = from; i < LIVE_SLOTS; i++) {
        float v = stick[i / 4 * 2 + (i % 4 >= 2)] * (i % 4 == 0 || i % 4 == 3 ? -1 : 1);     /* left and down are negative */
        int t = type[i] < NLIVE ? type[i] : 0;
        if (v < 0.05f || t <= LIVE_CHANNEL || v <= m->amt[t]) continue;
        m->amt[t] = v > 1 ? 1 : v; m->set[t] = set[i];
    }
}

/* Half-open spans: seeks and transport loop wraps need no mutable read cursor. */
const LiveSpan *live_at(const LiveLane *lane, double tick) {
    int lo = 0, hi = lane->n;
    while (lo < hi) {
        int i = (lo + hi) / 2;
        if (lane->span[i].end <= tick) lo = i + 1; else hi = i;
    }
    return lo < lane->n && lane->span[lo].start <= tick ? &lane->span[lo] : NULL;
}

void live_replay(LiveMix *m, float thrown[2], const LiveSpan *v) {
    for (int i = 0; i < 4; i++) {
        LiveAxis a = v->axis[i];
        float amount = a.amount / 127.f;
        if (a.type == LIVE_THROW_A || a.type == LIVE_THROW_B) thrown[a.type - LIVE_THROW_A] = amount * .6f;
        else if (a.type < NLIVE && amount > m->amt[a.type]) {
            m->amt[a.type] = amount; m->set[a.type] = a.set;
        }
    }
    for (int k = 0; k < 2; k++) thrown[k] += m->amt[LIVE_FXA + k] * m->set[LIVE_FXA + k] / 127.f;
}

#define RING 48000
static float sr = 44100;
static struct {
    float amt[NLIVE]; uint8_t set[NLIVE];
    float ic[3][2][2], hold[2], crush, gate, nz[2][2], stopg, speed;
    float rep[2 * RING], ring[2][RING];
    int   rep_on, rep_pos, rep_len, w, stopping, idle; double r;
    uint32_t rng;
} S;
void live_init(int rate) { sr = (float)rate; memset(&S, 0, sizeof S); S.gate = 1; S.rng = 1; }
/* a state-variable filter whose cutoff glides from g0 to g1; out: 0 low, 1 band, 2 high */
static void svf(float x[2][128], int n, float st[2][2], float g0, float g1, float k, int out, float wet0, float wet1) {
    const float dg = (g1 - g0) / n, dw = (wet1 - wet0) / n;
    for (int c = 0; c < 2; c++) {
        float g = g0, w = wet0, s1 = st[c][0], s2 = st[c][1];
        for (int i = 0; i < n; i++) {
            g += dg; w += dw;
            const float a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2, v3 = x[c][i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
            const float y = out == 0 ? v2 : out == 1 ? k * v1 : x[c][i] - k * v1 - v2;
            x[c][i] += (y - x[c][i]) * w;
        }
        st[c][0] = s1; st[c][1] = s2;
    }
}
static float warp(float hz) { return tanf(3.14159f * (hz > sr * .45f ? sr * .45f : hz) / sr); }
static float cut(int f, float a) { return f == 0 ? 20 * exp2f(8.643856f * a) : f == 1 ? 18000 * exp2f(-5.906891f * a) : 900 * exp2f(.6f * a); }

void live_render(float x[2][128], int n, const LiveMix *m, int on, double spt, double tick, int playing) {
    int busy = on || S.stopg > 0;
    for (int t = 2; t < NLIVE; t++) busy |= S.amt[t] > 0;
    if (!busy) { S.idle = 1; return; }                      /* off this page and everything has let go */
    if (S.idle) { S.idle = 0; S.rep_on = 0; S.stopping = 0; S.gate = 1; }
    float was[NLIVE]; const float glide = 1 - expf(-n / (0.012f * sr));
    for (int t = 2; t < NLIVE; t++) {
        was[t] = S.amt[t];
        S.amt[t] += (m->amt[t] - S.amt[t]) * glide;
        if (S.amt[t] < 1e-3f && m->amt[t] <= 0) S.amt[t] = 0;
        if (m->amt[t] > 0) S.set[t] = m->set[t];
    }
    /* TAPE STOP reads the mix of just now slower and slower */
    for (int i = 0; i < n; i++) { S.ring[0][S.w] = x[0][i]; S.ring[1][S.w] = x[1][i]; if (++S.w == RING) S.w = 0; }
    if (m->amt[LIVE_STOP] > .5f || S.stopg > 0) {
        const int go = m->amt[LIVE_STOP] > .5f; int w = S.w - n; if (w < 0) w += RING;
        if (go && !S.stopping) { S.stopping = 1; S.r = w; S.speed = 1; }
        if (!go) S.stopping = 0;
        const float dec = 1 / (float)(STOPT[S.set[LIVE_STOP] / 32 & 3] * TPB * spt > RING * 1.9f ? RING * 1.9f : STOPT[S.set[LIVE_STOP] / 32 & 3] * TPB * spt);
        for (int i = 0; i < n; i++) {
            S.stopg += go ? .01f : -.004f; if (S.stopg > 1) S.stopg = 1; if (S.stopg < 0) S.stopg = 0;
            const int a = (int)S.r, b = a + 1 == RING ? 0 : a + 1; const float f = (float)(S.r - a), end = S.speed < .08f ? S.speed / .08f : 1;
            for (int c = 0; c < 2; c++) { float v = (S.ring[c][a] + (S.ring[c][b] - S.ring[c][a]) * f) * end; x[c][i] += (v - x[c][i]) * S.stopg; }
            if (go) S.speed -= dec; if (S.speed < 0) S.speed = 0;
            S.r += S.speed; if (S.r >= RING) S.r -= RING;
        }
    }
    /* BEAT REPEAT: past half way it catches the next stretch and goes on repeating it */
    if (m->amt[LIVE_REPEAT] > .5f) {
        int len = (int)(NOTE[S.set[LIVE_REPEAT] / 16 & 7] * TPB * spt); if (len > RING) len = RING;
        if (!S.rep_on) { S.rep_on = 1; S.rep_pos = 0; S.rep_len = len; }
        else if (S.rep_on == 2 && len < S.rep_len) S.rep_len = len;                          /* shorter while it runs: a build-up */
        const int fade = (int)(.002f * sr);
        for (int i = 0; i < n; i++) {
            float *b = S.rep + 2 * S.rep_pos;
            if (S.rep_on == 1) { b[0] = x[0][i]; b[1] = x[1][i]; }
            else { int e = S.rep_len - S.rep_pos; float g = e < fade ? (float)e / fade : 1; x[0][i] = b[0] * g; x[1][i] = b[1] * g; }
            if (++S.rep_pos >= S.rep_len) { S.rep_pos = 0; S.rep_on = 2; }
        }
    } else S.rep_on = 0;
    if (S.amt[LIVE_NOISE] > 0) {
        float nz[2][128]; const float a0 = was[LIVE_NOISE], a1 = S.amt[LIVE_NOISE], lv = S.set[LIVE_NOISE] / 127.f * .35f;
        for (int i = 0; i < n; i++) { float a = a0 + (a1 - a0) * i / n; for (int c = 0; c < 2; c++) { S.rng = S.rng * 1664525u + 1013904223u; nz[c][i] = (int32_t)S.rng * (1.f / 2147483648.f) * a * lv; } }
        svf(nz, n, S.nz, warp(180 * exp2f(6 * a0)), warp(180 * exp2f(6 * a1)), .5f, 1, 1, 1);
        for (int c = 0; c < 2; c++) for (int i = 0; i < n; i++) x[c][i] += nz[c][i] * 2;
    }
    static const uint8_t FT[3] = { LIVE_HPF, LIVE_LPF, LIVE_BPF }, FO[3] = { 2, 0, 1 };
    for (int f = 0; f < 3; f++) {
        const int t = FT[f]; const float a0 = was[t], a1 = S.amt[t];
        if (a1 <= 0) { memset(S.ic[f], 0, sizeof S.ic[f]); continue; }
        const float k = 2 - 1.8f * S.set[t] / 127.f, w0 = a0 < .1f ? a0 * 10 : 1, w1 = a1 < .1f ? a1 * 10 : 1;
        svf(x, n, S.ic[f], warp(cut(f, a0)), warp(cut(f, a1)), k, FO[f], w0, w1);
    }
    if (S.amt[LIVE_CRUSH] > 0) {
        const float a = S.amt[LIVE_CRUSH] * S.set[LIVE_CRUSH] / 127.f, lev = exp2f(14 - 11 * a), inv = 1 / lev, step = exp2f(-5 * a), w = S.amt[LIVE_CRUSH] < .1f ? S.amt[LIVE_CRUSH] * 10 : 1;
        for (int i = 0; i < n; i++) {
            S.crush += step; if (S.crush >= 1) { S.crush -= 1; for (int c = 0; c < 2; c++) S.hold[c] = floorf(x[c][i] * lev + .5f) * inv; }
            for (int c = 0; c < 2; c++) x[c][i] += (S.hold[c] - x[c][i]) * w;
        }
    }
    if (S.amt[LIVE_GATE] > 0) {
        const double len = NOTE[S.set[LIVE_GATE] / 16 & 7] * TPB; static double run; double at = playing ? tick : (run += n / spt);
        const float k = 1 - expf(-1 / (.0015f * sr)), dep = S.amt[LIVE_GATE]; at = at / len - floor(at / len); const double inc = 1 / (len * spt);
        for (int i = 0; i < n; i++) {
            S.gate += ((at < .5 ? 1 : 0) - S.gate) * k; at += inc; if (at >= 1) at -= 1;
            const float g = 1 - dep * (1 - S.gate); x[0][i] *= g; x[1][i] *= g;
        }
    } else S.gate = 1;
    if (S.amt[LIVE_VOLUME] > 0 || was[LIVE_VOLUME] > 0) {
        const float d = S.set[LIVE_VOLUME] / 127.f, g0 = 1 - was[LIVE_VOLUME] * d, g1 = 1 - S.amt[LIVE_VOLUME] * d;
        for (int i = 0; i < n; i++) { const float g = g0 + (g1 - g0) * i / n; x[0][i] *= g * g; x[1][i] *= g * g; }
    }
}
