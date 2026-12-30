/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* sampler.c -- the voices of the SAMPLER (sampler.h). Envelopes, LFO, filter and pitch move every 16
 * samples; between two of those a voice is three plain loops: read, filter, add. */
#include "sampler.h"
#include <math.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

const char *const smp_mode_name[] = { "KEYBOARD", "ONE SHOT", "SLICES" }, *const smp_loop_name[] = { "OFF", "FORWARD", "PING-PONG" },
           *const smp_poly_name[] = { "POLYPHONIC", "ONE AT A TIME", "LEGATO" }, *const smp_filter_name[] = { "LOW PASS 12", "LOW PASS 24", "HIGH PASS", "BAND PASS" },
           *const smp_dest_name[] = { "PITCH", "FILTER", "LEVEL", "PAN" }, *const smp_cut_name[] = { "16 ATTACKS", "16 EVEN", "8 ATTACKS", "8 EVEN" };
enum { STEP = 16, OFF = 0, ATT, DEC, SUS, REL };
extern int g_rate;

typedef struct {
    uint8_t  st, track, note, mode, loop, poly, rev, ftype; int8_t dir;
    int32_t  delay, gate; uint32_t age;
    const int16_t *s16; const float *f32; int ch, zone;
    double   pos; float base, pitch, pitch_to;          /* base = the recording's own speed; pitch in semitones */
    int32_t  org, len, first, last, la, lb, xf;         /* its recording in the file; what plays of it, counted from there */
    float    amp, gl, gr, vel, env, sus, att, dec, rel, fenv, fsus, fatt, fdec, frel; uint8_t fst;
    float    lfo, fade, kill, in;                       /* kill < 1: another note or its end stops it, 5 ms; in = 0: START cuts into the sound, fade it in */
    float    tune, al, ar, dl, dr, pan;                 /* a slice's own tuning; loudness now and its slope */
    double   inc; float at_pitch, at_hz, at_res, a1, a2, a3, k, k0, b1, b2, b3, ic[2][4]; int filt, left, dead;
} Voice;
static Voice V[SMP_POOL]; static uint32_t g_age;
static struct { const SmpInst *in; int slot; uint8_t pp[SA_PADS][SA_PP]; unsigned turn; float last; } C[MAX_TRACKS];
static _Atomic uint32_t g_show[MAX_TRACKS];             /* for the screen: 1 | note | zone | position */

float smp_hz(float v) { return 30 * powf(600, v); }                         /* 30 Hz .. 18 kHz */
float smp_time(float v) { return .001f * powf(4000, v); }                   /* 1 ms .. 4 s */
float smp_tune(float v) { return (v * 127 - 64) * .5f; }
float smp_fine(float v) { return (v * 127 - 64) / 63; }
float smp_lfo_hz(float v) { return .05f * powf(400, v); }                   /* .05 .. 20 Hz */

void smp_snapshot(int t, const Track *tr) {
    const Sample *f = smp_track_file(tr);
    C[t].in = smp_track_inst(tr); C[t].slot = f ? (int)(f - g_samples) : -1;
    memcpy(C[t].pp, tr->sa_pp, sizeof C[t].pp);
}
int smp_zone(const SmpInst *in, int note, int vel, unsigned turn) {
    int best = -1, far = 999, n = 0;
    for (int pass = 0; pass < 2; pass++) {                                  /* the nearest key that has a recording for this velocity, then its takes */
        for (int i = 0; i < in->nz; i++) {
            const SmpZone *z = &in->z[i];
            if (vel < z->vlo || vel > z->vhi) continue;
            const int d = note < z->lo ? z->lo - note : note > z->hi ? note - z->hi : 0;
            if (!pass) { if (d < far) { far = d; best = i; n = 0; } if (d == far && z->root == in->z[best].root) n++; }
            else if (d == far && z->root == in->z[best].root && n && turn-- == 0) return i;
        }
        if (best < 0) return in->nz ? 0 : -1;
        turn %= (unsigned)(n ? n : 1);
    }
    return best;
}
static void ends(Voice *v) { if (v->kill >= 1) v->kill = .9999f; }
void smp_note_on(int t, int note, int vel, int delay, int gate, const float *p) {
    const SmpInst *in = C[t].in; const int16_t *pcm = in ? atomic_load_explicit(&in->pcm, memory_order_acquire) : 0;
    const Sample *own = !in && C[t].slot >= 0 && g_samples[C[t].slot].data ? &g_samples[C[t].slot] : 0;
    const int mode = smp_pick(p[SMP_MODE], SMP_MODES), poly = smp_pick(p[SMP_VOICES], SMP_POLYS);
    if (!pcm && !own) return;
    Voice *old = 0;
    for (int i = 0; i < SMP_POOL; i++) if (V[i].st && V[i].track == t && V[i].kill >= 1 && (!old || V[i].age > old->age)) old = &V[i];
    if (poly == SMP_LEGATO && mode == SMP_KEYS && old && old->st != REL) { old->pitch_to += note - old->note; old->note = (uint8_t)note; old->gate = gate < 0 ? -1 : gate + delay; return; }
    if (poly != SMP_POLY) for (int i = 0; i < SMP_POOL; i++) if (V[i].st && V[i].track == t) ends(&V[i]);
    int best = 0; uint32_t oldest = ~0u;
    for (int i = 0; i < SMP_POOL; i++) {
        if (!V[i].st) { best = i; break; }
        const uint32_t a = V[i].age + (V[i].st == REL || V[i].kill < 1 ? 0 : 0x40000000u);
        if (a < oldest) { oldest = a; best = i; }
    }
    Voice *v = &V[best]; memset(v, 0, sizeof *v);
    SmpZone z = { 0, 127, 60, 1, 127, 0, 0, 0, own ? (uint32_t)own->frames : 0, 0, 0 };
    if (in) { if ((v->zone = smp_zone(in, note, vel, C[t].turn++)) < 0) return; z = in->z[v->zone]; v->s16 = pcm; v->ch = in->ch; v->base = (float)in->rate / g_rate; }
    else { v->f32 = own->data; v->ch = 2; v->base = 1; }
    float gain = 1, pan = 0; int slice = -1;
    v->org = (int32_t)z.at; v->len = (int32_t)z.frames; v->rev = p[SMP_REVERSE] > .5f;
    v->first = (int32_t)(p[SMP_START] * v->len); v->last = (int32_t)(p[SMP_END] * v->len + .5f);
    if (mode == SMP_SLICE) {
        const SmpCuts *cut = in ? in->cuts : smp_file_cuts(own);
        if (cut) cut += smp_pick(p[SMP_CUT], SMP_CUTS);
        if (!cut || cut->n < 1) return;
        slice = ((note - SMP_ROOT_SLICE) % cut->n + cut->n) % cut->n;
        const uint8_t *o = C[t].pp[slice]; const int a = (int)cut->at[slice], b = (int)cut->at[slice + 1];
        v->org = in ? (int32_t)in->z[0].at : 0;
        v->first = a + (o[SA_START] ? (o[SA_START] - 1) * (b - a) / 128 : 0); v->last = v->first + (o[SA_LENGTH] ? (int)((int64_t)(b - v->first) * (o[SA_LENGTH] - 1) / 127) : b - v->first);
        v->len = (int32_t)cut->at[cut->n];
        if (o[SA_TUNE]) v->tune = (o[SA_TUNE] - 1 - 64) * .5f;
        if (o[SA_REVERSE]) v->rev = o[SA_REVERSE] - 1 > 63;
        if (o[SA_GAIN]) gain = (o[SA_GAIN] - 1) / 85.f;
        if (o[SAP_PAN]) pan = (o[SAP_PAN] - 1 - 64) / 63.f;
    }
    if (v->last - v->first < 32) { v->last = v->first + 32; if (v->last > v->len) { v->last = v->len; v->first = v->last > 32 ? v->last - 32 : 0; } }
    if (v->last - v->first < 8) return;
    v->loop = mode == SMP_KEYS ? (uint8_t)smp_pick(p[SMP_LOOP], SMP_LOOPS) : SMP_OFF;
    if (v->loop) {
        const int as_recorded = z.loopb > z.loopa && p[SMP_LOOPA] <= 0 && p[SMP_LOOPB] >= 1;
        v->la = as_recorded ? (int32_t)z.loopa : v->first + (int32_t)(p[SMP_LOOPA] * (v->last - v->first)); v->lb = as_recorded ? (int32_t)z.loopb : v->first + (int32_t)(p[SMP_LOOPB] * (v->last - v->first));
        if (v->la < v->first) v->la = v->first;
        if (v->lb > v->last) v->lb = v->last;
        if (v->lb - v->la < 64) v->loop = SMP_OFF;
        else if (v->loop == SMP_FORWARD && !as_recorded) {                  /* the end of the loop fades into what comes before its start; the library's loops have that in the file */
            v->xf = (int32_t)(p[SMP_XFADE] * p[SMP_XFADE] * .5f * g_rate * v->base); const int room = v->rev ? v->last - v->lb : v->la - v->first, most = room < v->lb - v->la ? room : v->lb - v->la;
            if (v->xf > most) v->xf = most;
        }
    }
    v->track = (uint8_t)t; v->note = (uint8_t)note; v->mode = (uint8_t)mode; v->poly = (uint8_t)poly; v->dir = v->rev ? -1 : 1; v->st = ATT; v->age = ++g_age; v->delay = delay;
    v->gate = mode == SMP_KEYS ? gate < 0 ? -1 : gate : -1; v->pos = v->rev ? v->last - 1 : v->first; v->in = (v->rev ? v->last < v->len : v->first > 0) ? 0 : 1; v->kill = 1;
    v->pitch_to = (slice >= 0 ? 0 : note - z.root) - z.cents * .01f; v->pitch = v->pitch_to;
    if (p[P_GLIDE] > .004f && slice < 0 && C[t].turn > 1) v->pitch += C[t].last - note;
    C[t].last = (float)note;
    v->vel = vel / 127.f; v->amp = powf(v->vel, in && in->nz > 1 ? 1.1f : 1.5f) * gain; v->pan = pan; v->at_pitch = v->at_hz = 1e9f;
    v->ftype = (uint8_t)smp_pick(p[P_FTYPE], SMP_FILTERS); v->sus = p[P_SUS]; v->fsus = p[P_FSUS]; v->fst = ATT;
    const float k = (float)STEP / g_rate;
    v->att = p[P_ATK] <= 0 ? 2 : k / smp_time(p[P_ATK]); v->dec = 1 - expf(-3 * k / smp_time(p[P_DEC])); v->rel = expf(-5 * k / (smp_time(p[P_REL]) + .002f));
    v->fatt = p[P_FATK] <= 0 ? 2 : k / smp_time(p[P_FATK]); v->fdec = 1 - expf(-3 * k / smp_time(p[P_FDCY])); v->frel = expf(-5 * k / (smp_time(p[P_FREL]) + .002f));
}
void smp_note_off(int t, int note) {
    for (int i = 0; i < SMP_POOL; i++) if (V[i].st && V[i].track == t && V[i].mode == SMP_KEYS && V[i].gate < 0 && (note < 0 || V[i].note == note)) V[i].gate = 0;
}
void smp_all_off(int t, int hard) {
    for (int i = 0; i < SMP_POOL; i++) if (V[i].st && (t < 0 || V[i].track == t)) { if (hard) V[i].st = OFF; else { V[i].mode = SMP_KEYS; V[i].gate = 0; } }
    for (int c = 0; c < MAX_TRACKS; c++) if (t < 0 || t == c) C[c].turn = 0;            /* the takes start over with the song */
}
void smp_forget(const void *pcm) { for (int i = 0; i < SMP_POOL; i++) if (V[i].st && ((const void *)V[i].s16 == pcm || (const void *)V[i].f32 == pcm)) V[i].st = OFF; }
int smp_voices(int t) { int n = 0; for (int i = 0; i < SMP_POOL; i++) n += V[i].st && (t < 0 || V[i].track == t); return n; }
int smp_held(void) { int n = 0; for (int i = 0; i < SMP_POOL; i++) n += V[i].st && V[i].st != REL && V[i].gate < 0 && V[i].mode == SMP_KEYS; return n; }
int smp_playing(int t, int *note, int *zone, float *pos) {
    const uint32_t s = atomic_load_explicit(&g_show[t], memory_order_relaxed);
    *note = s >> 1 & 127; *zone = s >> 8 & 255; *pos = (s >> 16) / 65535.f;
    return s & 1;
}

/* ---- one voice ---- */
/* four points around the position, both channels: Catmull-Rom */
#define CUBIC(D, S, F) ({ const float m_ = (D)[-(S)], a_ = (D)[0], b_ = (D)[S], c_ = (D)[2 * (S)], c = .5f * (b_ - m_), w = c + a_ - b_, q = w + a_ - b_ + .5f * (c_ - a_); ((q * (F) - (w + q)) * (F) + c) * (F) + a_; })
#define RUN(NAME, TYPE, CH, SCALE) \
static void NAME(const TYPE *restrict d, int64_t ph, int64_t inc, float *restrict l, float *restrict r, int n) { \
    if (inc == 1ll << 32 && !(uint32_t)ph) { d += (ph >> 32) * CH; for (int i = 0; i < n; i++) { l[i] = d[i * CH] * SCALE; if (CH == 2) r[i] = d[i * CH + 1] * SCALE; } return; } \
    for (int i = 0; i < n; i++, ph += inc) { \
        const TYPE *s = d + (ph >> 32) * CH; const float f = (float)(uint32_t)ph * 2.3283064e-10f; \
        l[i] = CUBIC(s, CH, f) * SCALE; if (CH == 2) { s++; r[i] = CUBIC(s, CH, f) * SCALE; } \
    } \
}
RUN(run_mono, int16_t, 1, 3.0517578e-5f)
RUN(run_stereo, int16_t, 2, 3.0517578e-5f)
RUN(run_file, float, 2, 1.f)
static inline float at(const Voice *v, int i, int c) {
    if (i < 0 || i >= v->len) return 0;
    const int64_t k = ((int64_t)v->org + i) * v->ch + (v->ch == 2 ? c : 0);
    return v->s16 ? v->s16[k] * 3.0517578e-5f : v->f32[k];
}
static float point(const Voice *v, double pos, int c, int seam) {           /* seam: past the end of the loop comes its start */
    const int i = (int)floor(pos); const float f = (float)(pos - i); float s[4];
    for (int k = 0; k < 4; k++) { int j = i + k - 1; if (seam && v->dir > 0 && j >= v->lb) j -= v->lb - v->la; if (seam && v->dir < 0 && j < v->la) j += v->lb - v->la; s[k] = at(v, j, c); }
    return CUBIC(s + 1, 1, f);
}
/* n samples of the recording, with its ends and its loop; the plain stretches go through RUN */
static void read_voice(Voice *v, float *l, float *r, int n) {
    const int span = v->lb - v->la;
    for (int i = 0; i < n; ) {
        const double inc = v->inc * v->dir; const int fwd = v->loop == SMP_FORWARD;
        const double lim = v->dir > 0 ? (v->loop ? v->lb - v->xf : v->last) - 3 : (v->loop ? v->la + v->xf : v->first) + 2;
        double left = (lim - v->pos) / inc; int k = left > n - i ? n - i : (int)left;
        if (k > 0 && v->pos >= 1 && v->pos < v->len - 3) {
            const int64_t ph = (int64_t)(v->pos * 4294967296.0), st = (int64_t)(inc * 4294967296.0);
            if (v->f32) run_file(v->f32 + (int64_t)v->org * 2, ph, st, l + i, r + i, k); else if (v->ch == 2) run_stereo(v->s16 + (int64_t)v->org * 2, ph, st, l + i, r + i, k); else run_mono(v->s16 + v->org, ph, st, l + i, r + i, k);
            v->pos += inc * k; i += k;
            continue;
        }
        float w = 0; double other = 0;                                      /* the loop's crossfade */
        if (fwd && v->xf) { const double in = v->dir > 0 ? v->pos - (v->lb - v->xf) : v->la + v->xf - v->pos; if (in > 0 && (v->dir > 0 || v->pos >= v->la)) { w = (float)(in / v->xf); if (w > 1) w = 1; other = v->pos - span * v->dir; } }
        for (int c = 0; c < v->ch; c++) {
            float y = point(v, v->pos, c, fwd && !v->xf);
            if (w > 0) y = y * (1 - w) * sqrtf(1 + 2 * w) + point(v, other, c, 0) * w * sqrtf(3 - 2 * w);      /* equal power, without a kink at either end */
            (c ? r : l)[i] = y;
        }
        v->pos += inc; i++;
        if (fwd) { if (v->dir > 0) while (v->pos >= v->lb) v->pos -= span; else while (v->pos < v->la) v->pos += span; }
        else if (v->loop) { if (v->dir > 0 && v->pos > v->lb - 1) { v->pos = 2.0 * (v->lb - 1) - v->pos; v->dir = -1; } else if (v->dir < 0 && v->pos < v->la) { v->pos = 2.0 * v->la - v->pos; v->dir = 1; } }
        else if (v->pos >= v->last || v->pos < v->first) { v->dead = 1; for (; i < n; i++) l[i] = r[i] = 0; }
    }
}
/* everything that moves, once per STEP samples */
static void control(Voice *v, const float *p) {
    const float k = (float)STEP / g_rate, two_pi = 6.2831853f;
    int over = 0;
    if (!v->gate && v->st != REL) v->st = v->fst = REL;
    if (v->st == ATT) { v->env += v->att; if (v->env >= 1) { v->env = 1; v->st = DEC; } }
    else if (v->st == DEC) v->env += (v->sus - v->env) * v->dec;
    else { v->env *= v->rel; if (v->env < 3e-4f) over = 1; }
    if (v->fst == ATT) { v->fenv += v->fatt; if (v->fenv >= 1) { v->fenv = 1; v->fst = DEC; } }
    else if (v->fst == DEC) v->fenv += (v->fsus - v->fenv) * v->fdec;
    else v->fenv *= v->frel;
    const float amt = p[P_LFO_AMT]; float lfo = 0; const int dest = smp_pick(p[P_LFO_DEST], SMP_DESTS);
    if (amt > .004f) {
        v->lfo += smp_lfo_hz(p[P_LFO_RATE]) * k; v->lfo -= floorf(v->lfo);
        v->fade = p[SMP_FADE] <= .004f ? 1 : v->fade + k / smp_time(p[SMP_FADE]); if (v->fade > 1) v->fade = 1;
        lfo = sinf(v->lfo * two_pi) * v->fade;
    }
    if (v->pitch != v->pitch_to) { const float g = p[P_GLIDE] <= .004f ? 1 : 1 - expf(-4 * k / smp_time(p[P_GLIDE] * .8f)); v->pitch += (v->pitch_to - v->pitch) * g; if (fabsf(v->pitch_to - v->pitch) < .003f) v->pitch = v->pitch_to; }
    const float pitch = v->pitch + v->tune + smp_tune(p[SMP_TUNE]) + smp_fine(p[SMP_FINE]) + (dest == SMP_TO_PITCH ? lfo * amt * amt * 12 : 0);
    if (pitch != v->at_pitch) { v->at_pitch = pitch; v->inc = pitch == 0 ? v->base : v->base * exp2f(pitch / 12); if (v->inc > 32) v->inc = 32; }
    /* the filter: off when it is open anyway */
    const float oct = smp_tune(p[SMP_FENV]) / 32 * 8 * v->fenv + (dest == SMP_TO_FILTER ? lfo * amt * 4 : 0) - p[P_VELF] * (1 - v->vel) * 5, res = p[SMP_RES];
    const float hz = 4.9068906f + 9.2288187f * p[SMP_CUTOFF] + oct;           /* log2 of smp_hz */
    if (hz != v->at_hz || res != v->at_res) {
        v->at_hz = hz; v->at_res = res;
        float f = exp2f(hz); const float top = g_rate * .45f; const int was = v->filt;
        v->filt = v->ftype > SMP_LP24 || f < 17000 || (res > .1f && f < 19000); if (f > top) f = top; if (f < 16) f = 16;
        if (v->filt) {
            const float g = tanf(3.1415927f * f / g_rate); v->k = 1.4142f - 1.36f * res; v->k0 = v->ftype == SMP_LP24 ? 1.5f - .5f * res : 1.4142f;
            v->a1 = 1 / (1 + g * (g + v->k)); v->a2 = g * v->a1; v->a3 = g * v->a2; v->b1 = 1 / (1 + g * (g + v->k0)); v->b2 = g * v->b1; v->b3 = g * v->b2;
            if (!was && v->ftype > SMP_LP24) memset(v->ic, 0, sizeof v->ic);
        }
    }
    /* loudness */
    if (v->kill < 1) { v->kill -= STEP / (.005f * g_rate); if (v->kill <= 0) { v->kill = 0; over = 1; } }
    else if (!v->loop) { const double rest = (v->dir > 0 ? v->last - v->pos : v->pos - v->first) / v->inc; if (rest < .005 * g_rate + STEP) ends(v); }
    float a = over ? 0 : v->amp * v->env * v->env * v->kill, pan = v->pan;
    if (dest == SMP_TO_LEVEL) a *= 1 - amt * (.5f - .5f * lfo);
    if (dest == SMP_TO_PAN) { pan += lfo * amt; pan = pan > 1 ? 1 : pan < -1 ? -1 : pan; }
    const float tl = a * (pan > 0 ? 1 - pan : 1), tr = a * (pan < 0 ? 1 + pan : 1);
    if (v->in >= 1) { v->al = tl; v->ar = tr; v->in = -1; } else if (v->in >= 0) { v->al = v->ar = 0; v->in = -1; }
    v->dl = (tl - v->al) / STEP; v->dr = (tr - v->ar) / STEP; v->left = STEP; if (over) v->dead = 2;
}
/* Cytomic state variable filter; the 24 dB low pass is two in a row */
static void svf(float *x, int n, float a1, float a2, float a3, float k, float *s1, float *s2, int type) {
    float z1 = *s1, z2 = *s2;
#define SVF(OUT) for (int i = 0; i < n; i++) { const float v0 = x[i], v3 = v0 - z2, b = a1 * z1 + a2 * v3, lo = z2 + a2 * z1 + a3 * v3; z1 = 2 * b - z1; z2 = 2 * lo - z2; x[i] = OUT; }
    if (type <= SMP_LP24) SVF(lo) else if (type == SMP_HP) SVF(v0 - k * b - lo) else SVF(k * b)
    *s1 = z1 + 1e-18f; *s2 = z2;
}
static void render_voice(Voice *v, const float *p, float *l, float *r, int n) {
    float bl[STEP], br[STEP]; const float drive = p[P_DRIVE];
    while (n > 0) {
        if (v->left <= 0) { if (v->dead) { v->st = OFF; return; } control(v, p); }
        int m = v->left < n ? v->left : n; if (v->gate > 0 && v->gate < m) m = v->gate;
        read_voice(v, bl, br, m);
        const int two = v->ch == 2;
        for (int c = 0; c <= two; c++) {
            float *x = c ? br : bl;
            if (v->filt) { if (v->ftype == SMP_LP24) svf(x, m, v->b1, v->b2, v->b3, v->k0, &v->ic[c][2], &v->ic[c][3], SMP_LP24); svf(x, m, v->a1, v->a2, v->a3, v->k, &v->ic[c][0], &v->ic[c][1], v->ftype); }
            else { v->ic[c][0] = v->ic[c][2] = 0; v->ic[c][1] = v->ic[c][3] = x[m - 1]; }           /* what an open filter would hold: it can close without a click */
            if (drive > .004f) { const float g = 1 + drive * drive * 15, o = 1 / (1 + drive * 1.6f); for (int i = 0; i < m; i++) { float y = x[i] * g; y = y > 3 ? 3 : y < -3 ? -3 : y; x[i] = y * (27 + y * y) / (27 + 9 * y * y) * o; } }
        }
        const float *s = two ? br : bl; const float al = v->al, ar = v->ar, dl = v->dl, dr = v->dr;
        for (int i = 0; i < m; i++) { l[i] += bl[i] * (al + dl * i); r[i] += s[i] * (ar + dr * i); }
        v->al += dl * m; v->ar += dr * m; v->left -= m; if (v->gate > 0) v->gate -= m;
        l += m; r += m; n -= m;
    }
}
int smp_render(int t, float *l, float *r, int n, const float *p) {
    int any = 0; const Voice *b = 0;
    for (int i = 0; i < SMP_POOL; i++) {
        Voice *v = &V[i]; if (!v->st || v->track != t) continue;
        any = 1; int off = 0;
        if (v->delay > 0) { if (v->delay >= n) { v->delay -= n; continue; } off = v->delay; v->delay = 0; }
        render_voice(v, p, l + off, r + off, n - off);
        if (v->st && v->kill >= 1 && (!b || v->age > b->age)) b = v;
    }
    uint32_t s = 0;
    if (b && b->len > 0) { double q = b->pos / b->len * 65535; s = 1u | (uint32_t)b->note << 1 | (uint32_t)(b->zone & 255) << 8 | (uint32_t)(q < 0 ? 0 : q > 65535 ? 65535 : q) << 16; }
    atomic_store_explicit(&g_show[t], s, memory_order_relaxed);
    return any;
}
/* how much of a frequency passes, for the picture */
float smp_filter_gain(int type, float hz, float res, float x) {
    const float w = x / hz, k = 1.4142f - 1.36f * res, re = 1 - w * w, den = re * re + k * k * w * w, one = type == SMP_HP ? w * w / sqrtf(den) : type == SMP_BP ? k * w / sqrtf(den) : 1 / sqrtf(den);
    if (type != SMP_LP24) return one;
    const float k0 = 1.5f - .5f * res; return one / sqrtf(re * re + k0 * k0 * w * w);
}

/* ---- where a loop is cut: at its loudest attacks, or in even steps ---- */
void smp_find_cuts(const int16_t *s16, const float *f32, int ch, int rate, uint32_t frames, SmpCuts c[SMP_CUTS]) {
    enum { HOPS = 4096 };
    static float e[HOPS + 1]; float rise[HOPS];
    int hop = rate / 500; while ((int)(frames / (uint32_t)hop) > HOPS) hop *= 2;
    const int nh = (int)(frames / (uint32_t)hop);
    for (int h = 0; h < nh; h++) {
        float s = 0, was = 0;
        for (int i = 0; i < hop; i++) { const int64_t k = ((int64_t)h * hop + i) * ch; const float x = s16 ? s16[k] * 3.0517578e-5f : f32[k], d = x - was; was = x; if (i) s += x * x * .25f + d * d; }       /* the bright part counts more: hats over a kick */
        e[h] = logf(s / hop + 1e-7f);
    }
    for (int h = 0; h < nh; h++) { float lo = 0; int k = 0; for (int q = h - 5; q < h; q++) if (q >= 0) { lo += e[q]; k++; } rise[h] = k ? e[h] - lo / k : 0; if (h && h + 1 < nh && e[h + 1] > e[h] && rise[h] < 1.5f) rise[h] *= .5f; }
    for (int s = 0; s < SMP_CUTS; s++) {
        SmpCuts *q = &c[s]; const int most = s < 2 ? 16 : 8; q->n = 0;
        if (s & 1) { for (int i = 0; i < most; i++) q->at[q->n++] = (uint32_t)((uint64_t)frames * (unsigned)i / (unsigned)most); }
        else {
            const int gap = nh / most / 2 + 1; int pick[16], np = 1; pick[0] = 0;
            while (np < most) {
                int b = -1; float top = 1.2f;
                for (int h = gap; h < nh - gap / 2; h++) { if (rise[h] <= top) continue; int ok = 1; for (int i = 0; i < np; i++) if (abs(pick[i] - h) < gap) ok = 0; if (ok) { top = rise[h]; b = h; } }
                if (b < 0) break;
                pick[np++] = b;
            }
            for (int i = 1; i < np; i++) for (int j = i; j > 1 && pick[j - 1] > pick[j]; j--) { const int x = pick[j]; pick[j] = pick[j - 1]; pick[j - 1] = x; }
            for (int i = 0; i < np; i++) { int64_t a = (int64_t)pick[i] * hop - rate / 700; q->at[q->n++] = i && a > 0 ? (uint32_t)a : 0; }                  /* a moment early, or the click of the attack is lost */
        }
        q->at[q->n] = frames;
    }
}
