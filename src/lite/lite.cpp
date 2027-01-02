/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* lite.cpp -- WAVE4ALL LITE, the built-in synthesizer: voices, notes and channels.
 * tables.h has the wavetables, voice.h the sound of one voice, simd.h the vector types. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include <utility>
extern "C" {
#include "../song.h"
}
#include "lite.h"
#ifndef M_PI                                   /* Windows */
#define M_PI 3.14159265358979323846
#endif
#include "simd.h"
#include "tables.h"
#include "voice.h"

const char *const lite_dest_name[LITE_DESTS] = { "FILTER", "PITCH", "POSITION", "LEVEL", "PAN", "FM" };
const char *const lite_shape_name[LITE_SHAPES] = { "SINE", "TRIANGLE", "SQUARE", "SAW", "RANDOM" };
static const float STEP_BEATS[] = { 16, 8, 4, 3, 2, 1.5f, 1, .75f, 2 / 3.f, .5f, .375f, 1 / 3.f, .25f, 1 / 6.f, .125f, .0625f };
const char *const lite_step_name[] = { "4 BARS", "2 BARS", "1 BAR", "1/2 D", "1/2", "1/4 D", "1/4", "1/8 D", "1/4 T", "1/8", "1/16 D", "1/8 T", "1/16", "1/16 T", "1/32", "1/64" };
enum { NSTEP = sizeof STEP_BEATS / sizeof *STEP_BEATS };

/* ---- what a knob position means ---- */
int lite_table(float v) { return (int)(clamp01(v) * (LITE_TABLES - 1) + .5f); }
const char *lite_table_name(int t) { return LT_NAME[t >= 0 && t < LITE_TABLES ? t : 0]; }
int lite_unison(float v) { return 1 + (int)(clamp01(v) * 7.99f); }
int lite_filter(float v) { return (int)(clamp01(v) * (LITE_FILTERS - .01f)); }
int lite_dest(float v) { return (int)(clamp01(v) * (LITE_DESTS - .01f)); }
int lite_shape(float v) { return (int)(clamp01(v) * (LITE_SHAPES - .01f)); }
int lite_step(float v) { return (int)(clamp01(v) * (NSTEP - .01f)); }
float lite_detune_cents(float v) { return 8 * v + 92 * v * v; }

/* ---- voices ---- */
static Voice V[LITE_POOL + 16];                    /* the last 16: room for voices that are fading out after a steal */
static int g_limit = 24, g_top;                    /* no voice from g_top on is in use */
static uint32_t g_age;
static float g_last[MAX_TRACKS];                   /* the channel's last note, for the glide */
struct Chorus { float buf[2048]; int w, tail; float ph, low, hp[2]; };
static Chorus CH[MAX_TRACKS];

void lite_voices_max(int n) { g_limit = n < 4 ? 4 : n > LITE_POOL ? LITE_POOL : n; }
int lite_voices_limit(void) { return g_limit; }
int lite_voices(int t) { int n = 0; for (int i = 0; i < g_top; i++) { const Voice &v = V[i]; n += v.st && (t < 0 || v.track == t); } return n; }
int lite_active(int t) { return CH[t].tail > 0 || lite_voices(t); }
int lite_held(void) { int n = 0; for (const Voice &v : V) n += v.st && v.st != ST_REL && v.gate < 0; return n; }

static std::atomic<int> g_next_table;
static void lite_forget(void);                       /* render.h: what the channels' settings were */
void lite_plan(int rate) { lt_rate = (float)rate; table_layout(); memset(V, 0, sizeof V); memset(CH, 0, sizeof CH); g_next_table = 1; lite_forget(); }
void lite_work(void) { for (int t; (t = g_next_table.fetch_add(1)) < LITE_TABLES; ) table_build(t); }

void lite_note_on(int t, int note, int vel, int delay, int gate, int mono, const float *p) {
    lite_note_expr(t, note, vel, delay, gate, mono, p, 0);
}
void lite_note_expr(int t, int note, int vel, int delay, int gate, int mono, const float *p, int accent) {
    if (note < 0 || note > 127) return;
    if (mono) {
        for (int i = 0; i < g_top; i++) if (Voice &v = V[i];      /* the note before is still held: slide to the new one */
                v.st && v.st != ST_REL && !v.dying && v.track == t && v.delay == 0 && !(v.gate >= 0 && v.gate <= delay)) {
                v.accent = accent;
                v.to = (float)note; v.note = (uint8_t)note; v.gate = gate < 0 ? gate : gate + delay; v.vel = vel / 127.f; g_last[t] = (float)note;
                return;
            }
        for (int i = 0; i < g_top; i++) if (Voice &v = V[i]; v.st && v.track == t && v.delay < delay + 1) v.dying = 2;   /* one note at a time */
    } else for (int i = 0; i < g_top; i++) if (Voice &v = V[i]; v.st && v.track == t && v.note == note && !v.dying && v.delay == 0) v.dying = 1;   /* the same key again */
    int live = 0, slot = -1, victim = -1; uint32_t oldest = 0xffffffffu;
    for (int i = 0; i < (int)(sizeof V / sizeof *V); i++) {
        if (!V[i].st) { if (slot < 0) slot = i; if (i >= g_top) break; continue; }
        if (V[i].dying) continue;
        live++;
        uint32_t a = V[i].age + (V[i].st == ST_REL ? 0 : 0x40000000u);
        if (a < oldest) { oldest = a; victim = i; }
    }
    if (live >= g_limit && victim >= 0) V[victim].dying = 1;
    if (slot < 0) slot = victim >= 0 ? victim : 0;
    Voice &v = V[slot];
    if (slot >= g_top) g_top = slot + 1;
    uint32_t seed = (++g_age) * 2654435761u ^ (uint32_t)(t * 7919 + note * 104729);
    memset(&v, 0, sizeof v);
    v.rng = seed; v.st = v.fst = ST_ATT; v.track = (uint8_t)t; v.note = (uint8_t)note; v.fresh = 1;
    v.delay = delay; v.gate = gate; v.age = g_age; v.vel = vel / 127.f; v.kill = 1;
    v.accent = accent;
    v.semi = v.to = (float)note;
    for (int i = 0; i < 3; i++) rnd(&v.rng);
    v.tune = rnd(&v.rng) * .012f; v.warm = rnd(&v.rng) * .006f;
    for (int i = 0; i < 2 * UNI; i++) { rnd(&v.rng); v.ph[i] = v.rng; }
    if (lite_unison(p[P_M8]) == 1) v.ph[0] = v.ph[UNI] = 0;         /* one oscillator: every hit starts the same way */
    for (int k = 0; k < 2; k++) { v.hold[k][0] = 0; v.hold[k][1] = rnd(&v.rng); }
    g_last[t] = (float)note;
}
void lite_note_off(int t, int note) {
    for (Voice &v : V)
        if (v.st && v.st != ST_REL && v.track == t && (note < 0 || (v.note == note && v.gate < 0))) v.gate = v.delay > 0 && note >= 0 ? 1 : 0;
}
void lite_all_off(int t, int hard) {
    for (Voice &v : V) if (v.st && (t < 0 || v.track == t)) { if (hard) v.st = ST_FREE; else v.gate = 0; }
    if (hard && t < 0) g_age = 0;                                   /* the same song renders the same way twice */
    if (hard) for (int i = 0; i < MAX_TRACKS; i++) if (t < 0 || i == t) memset(&CH[i], 0, sizeof CH[i]);
}

/* ---- a channel's settings ---- */
static void read_chan(Chan &c, const float *p, double bpm) {
    for (int k = 0; k < UNI; k++) c.rel1[k] = c.rel2[k] = c.gl1[k] = c.gr1[k] = c.gl2[k] = c.gr2[k] = 0;
    c.t1 = lite_table(p[P_M1]); c.t2 = lite_table(p[P_M3]);
    if (p[P_LEVEL1] < .004f) c.t1 = 0;
    c.fmamt = p[P_FM]; c.fm = 0;
    c.uni = lite_unison(p[P_M8]);
    const float cents = lite_detune_cents(p[P_DETUNE]), w = p[P_WIDTH], norm = 1 / sqrtf((float)c.uni);
    const int pv = (int)(p[P_PITCH2] * 127 + .5f);
    const float iv = pv ? (float)(pv - 64) : 0;
    for (int k = 0; k < c.uni; k++) {
        float s = c.uni > 1 ? 2.f * k / (c.uni - 1) - 1 : 0, d = (s < 0 ? -1 : 1) * powf(fabsf(s), 1.3f), pan = c.uni & 1 ? s : k & 1 ? -s : s;
        if (c.uni == 1) { c.rel1[k] = exp2f(-cents * .25f / 1200); c.rel2[k] = exp2f(iv / 12 + cents * .25f / 1200); pan = .35f; }
        else { c.rel1[k] = exp2f(d * cents * .5f / 1200); c.rel2[k] = exp2f(iv / 12 + (d * .93f + .06f) * cents * .5f / 1200); }
        pan *= w;
        const float a = sqrtf(1 - pan) * norm, b = sqrtf(1 + pan) * norm;     /* oscillator 2 mirrors oscillator 1 */
        c.gl1[k] = a * p[P_LEVEL1]; c.gr1[k] = b * p[P_LEVEL1]; c.gl2[k] = b * p[P_LEVEL2]; c.gr2[k] = a * p[P_LEVEL2];
    }
    c.pos1 = p[P_M2]; c.pos2 = p[P_M4]; c.sub = p[P_SUB] * 1.2f; c.noise = p[P_NOISE] * p[P_NOISE] * .8f;
    c.cut = p[P_M5]; c.envamt = p[P_M7]; c.velf = p[P_VELF] * .5f; c.key = p[P_FKEY]; c.curve = 1 + (p[P_FCURVE] - .5f) * 2; c.depth = p[P_ADEPTH];
    c.penv = p[P_PENV] * p[P_PENV] * 48; c.posenv = p[P_POSENV];
    c.res = p[P_M6] * (1.6f + 2.5f * p[P_M6]);
    c.glide = p[P_GLIDE] > .004f ? .01f * exp2f(5.6f * p[P_GLIDE]) : .012f;
    c.att = 1.547f / lt_ln2_time(p[P_ATK]); c.dec = 1 / lt_ln2_time(p[P_DEC]); c.sus = p[P_SUS]; c.rel = 1 / fmaxf(lt_ln2_time(p[P_REL]), .003f);      /* never a click */
    c.fst_on = p[P_FATK] > 0 || p[P_FDCY] > 0 || p[P_FSUS] > 0 || p[P_FREL] > 0;
    c.fatt = 1.547f / lt_ln2_time(p[P_FATK]); c.fdec = 1 / lt_ln2_time(p[P_FDCY]); c.fsus = p[P_FSUS]; c.frel = 1 / lt_ln2_time(p[P_FREL]);
    static const int PR[2] = { P_LFO_RATE, P_LFO2_RATE }, PA[2] = { P_LFO_AMT, P_LFO2_AMT }, PD[2] = { P_LFO_DEST, P_LFO2_DEST }, PS[2] = { P_LFO_SHAPE, P_LFO2_SHAPE };
    for (int k = 0; k < 2; k++) {
        c.linc[k] = p[P_LSYNC] > .5f ? (float)(bpm / 60 / STEP_BEATS[lite_step(p[PR[k]])]) : .05f * exp2f(8.643856f * p[PR[k]]);
        c.lamt[k] = p[PA[k]]; c.dest[k] = lite_dest(p[PD[k]]); c.shape[k] = lite_shape(p[PS[k]]);
    }
    c.fm = c.t1 && c.t2 && (c.fmamt > .004f || (c.dest[0] == D_FM && c.lamt[0] > 0) || (c.dest[1] == D_FM && c.lamt[1] > 0));
    /* DRIVE: how far into the curve; the gain after it keeps the level where it was */
    const float d = p[P_DRIVE], pre = .3f + .55f * p[P_M6] * p[P_M6] + 7.5f * d * d;
    c.pre = pre; c.post = .5f / softf(.5f * pre);
    memcpy(c.mix, FMIX[lite_filter(p[P_FTYPE])], sizeof c.mix);
    c.lp24 = lite_filter(p[P_FTYPE]) == 0;
    c.chorus = p[P_CHORUS]; c.bpm = bpm;
    const float k[6] = { c.att, c.dec, c.rel, c.fatt, c.fdec, c.frel }; for (int i = 0; i < 6; i++) c.e16[i] = expf(-CTL / lt_rate * k[i]);
}

#include "render.h"
