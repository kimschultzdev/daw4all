/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * STEPS / STEP SEQUENCER: 8 tracks x 64 steps, each track with its own length, rate and direction
 * (polymeter and polyrhythm for free), per-step chance, rolls, push/pull, conditions, chords, CC.
 * The 8 tricks are live and non-destructive; hold a trick + SAVE to bake it into the pattern. */
#include "s4a.h"
#include "ui.h"

#define NTR 8
#define NST 64
typedef struct { uint8_t note, vel, len, chance, flags; int8_t push; uint8_t cond, cc; } Step;   /* len: 1/8 steps */
#define SF_ON 1
#define SF_ACC 2
#define SF_SLIDE 4
#define S_ROLL(s) ((((s)->flags >> 3) & 7) + 1)
#define S_CHORD(s) ((s)->cond >> 5)
#define S_COND(s) ((s)->cond & 31)
enum { TT_NOTE, TT_DRUM };
enum { DIR_FWD, DIR_BACK, DIR_PING, DIR_PEND, DIR_RAND, DIR_DRUNK, NDIR };
typedef struct {
    uint8_t len, rate, dir, part, type, voice, lock, swing;
    int8_t transpose;
    uint8_t vel, gate, cc, mute, solo, ek, er;
} Track;
typedef struct { Track tr[NTR]; Step st[NTR][NST]; } Pattern;
static Pattern P;

static const uint16_t RATE_P[10] = {12, 16, 24, 32, 36, 48, 64, 96, 192, 384};
static const char *const RATE_N[10] = {"1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/4", "1/2", "1 BAR"};
static const char *const DIR_N[NDIR][2] = {{"FORWARD", "FORWARD"}, {"BACKWARD", "REVERSE"}, {"BOUNCE", "PING-PONG"},
                                           {"SWING", "PENDULUM"}, {"RANDOM", "RANDOM"}, {"WANDER", "BROWNIAN"}};
static const char *const COND_N[14] = {"ALWAYS", "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4",
                                       "FILL", "NOT FILL", "FIRST", "NOT 1ST"};
static const char *const CHORD_N[8][2] = {{"-", "-"}, {"TRIAD", "TRIAD"}, {"FOUR", "7TH"}, {"POWER", "5"}, {"OCTAVE", "8VA"},
                                          {"WAIT", "SUS4"}, {"OPEN", "SUS2"}, {"RICH", "9TH"}};

/* runtime */
static uint32_t next_at[NTR], cnt[NTR], st_c0[NTR];
static int drunk[NTR], last_pos[NTR];
static uint32_t last_ms[NTR];
static int sel, page, view, kpage, rec, rec_oct, rec_cursor;
static uint32_t held_steps;          /* white keys held: steps of the page */
static uint8_t held_edited;
static int fill_held, mute_mod, solo_mod;
static uint32_t seed = 12345;

static uint32_t hash4(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du ^ d * 0x27D4EB2Fu;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}

/* ------------------------------------------------------------------ the default pattern --- */
static void track_init(int i, int part, int type, int voice)
{
    Track *t = &P.tr[i];
    *t = (Track){16, 2, DIR_FWD, (uint8_t)part, (uint8_t)type, (uint8_t)voice, 1, 0, 0, 100, 100, 255, 0, 0, 0, 0};
    for (int s = 0; s < NST; s++) P.st[i][s] = (Step){(uint8_t)(type == TT_DRUM ? voice : 57), 100, 6, 100, 0, 0, 0, 255};
}
static void set_on(int i, int s, int note, int vel)
{
    Step *st = &P.st[i][s];
    st->flags |= SF_ON;
    if (note >= 0) st->note = (uint8_t)note;
    st->vel = (uint8_t)vel;
}
static void pattern_default(void)
{
    track_init(0, PART_DRUMS, TT_DRUM, DV_KICK);
    track_init(1, PART_DRUMS, TT_DRUM, DV_CLAP);
    track_init(2, PART_DRUMS, TT_DRUM, DV_CH);
    track_init(3, PART_DRUMS, TT_DRUM, DV_OH);
    track_init(4, PART_BASS, TT_NOTE, 0);
    track_init(5, PART_LEAD, TT_NOTE, 0);
    track_init(6, PART_CHORDS, TT_NOTE, 0);
    track_init(7, PART_AUXA, TT_NOTE, 0);
    for (int s = 0; s < 16; s += 4) set_on(0, s, -1, 120);
    set_on(1, 4, -1, 110);
    set_on(1, 12, -1, 110);
    for (int s = 0; s < 16; s++) set_on(2, s, -1, s % 2 ? 70 : 95);
    for (int s = 2; s < 16; s += 4) set_on(3, s, -1, 90);
    static const int8_t bass[16] = {-1, -1, 45, -1, -1, -1, 45, 57, -1, -1, 48, -1, -1, -1, 43, 45};
    for (int s = 0; s < 16; s++)
        if (bass[s] >= 0) set_on(4, s, bass[s], 105);
    P.st[4][7].flags |= SF_ACC;
    P.tr[5].mute = 0;
    P.tr[6].rate = 7;               /* chords: quarter notes, 4 steps */
    P.tr[6].len = 8;
    set_on(6, 0, 57, 90); P.st[6][0].cond = 1 << 5; P.st[6][0].len = 48;
    set_on(6, 4, 53, 90); P.st[6][4].cond = 1 << 5; P.st[6][4].len = 48;
}

/* ------------------------------------------------------------------ tricks --- */
#define C_STUT RGB(255, 120, 60)
static const TrickDef TRICKS[NTRICK] = {
    {"STUTTER", "BEAT REPEAT", TK_LATCH, {{"SIZE", "SIZE"}, {"ROLL", "SUBDIV"}, {"DRIFT", "PITCH"}, {"FADE", "DECAY"}},
     {1, 1, -12, 0}, {16, 4, 12, 100}, {2, 1, 0, 0}, C_STUT},
    {"ROTATE", "ROTATION", TK_LATCH, {{"THIS", "TRACK"}, {"ALL", "ALL"}, {"PUSH", "MICRO"}, {"WHICH", "SCOPE"}},
     {-16, -16, -12, 0}, {16, 16, 12, 3}, {1, 0, 0, 0}, RGB(80, 180, 255)},
    {"DYNAMICS", "CRESC/DIM", TK_LATCH, {{"SHAPE", "SHAPE"}, {"AMOUNT", "DEPTH"}, {"LOOSE", "HUMANIZE"}, {"GATE", "ARTIC."}},
     {0, 0, 0, -50}, {3, 100, 30, 100}, {0, 60, 8, 0}, RGB(255, 200, 40)},
    {"WOBBLE", "LFO", TK_LATCH, {{"WHAT", "TARGET"}, {"SPEED", "PERIOD"}, {"DEPTH", "DEPTH"}, {"WAVE", "WAVE"}},
     {0, 1, 0, 0}, {4, 32, 100, 3}, {1, 8, 60, 0}, RGB(170, 110, 255)},
    {"MUTATE", "VARIATION", TK_LATCH, {{"CHANCE", "PROB"}, {"RANGE", "RANGE"}, {"MORE/LESS", "DENSITY"}, {"FREEZE", "FREEZE"}},
     {0, 1, -50, 0}, {100, 12, 50, 1}, {30, 3, 0, 0}, RGB(60, 210, 120)},
    {"MIRROR", "RETRO/INV", TK_LATCH, {{"MODE", "MODE"}, {"AXIS", "AXIS"}, {"EVERY", "ALTERNATE"}, {"WHICH", "SCOPE"}},
     {0, 36, 0, 0}, {2, 96, 4, 3}, {0, 60, 0, 1}, RGB(255, 90, 170)},
    {"ROLLS", "RATCHET", TK_LATCH, {{"ROLLS", "RATCHET"}, {"CHANCE", "PROB"}, {"RAMP", "VEL RAMP"}, {"CLIMB", "TRILL"}},
     {2, 0, -50, 0}, {8, 100, 50, 12}, {3, 50, 20, 0}, RGB(255, 150, 200)},
    {"SPEED", "AUG/DIM", TK_LATCH, {{"SPEED", "RATIO"}, {"CUT", "LOOP CUT"}, {"SWING", "SWING"}, {"WHICH", "SCOPE"}},
     {0, 0, 50, 0}, {4, 16, 75, 3}, {4, 0, 50, 1}, RGB(0, 200, 230)},
};
static int scope_ok(int t, int i)
{
    int k = E_STEPS.ts[t].p[3];
    switch (k) {
    case 0: return i == sel;
    case 1: return 1;
    case 2: return P.tr[i].type == TT_DRUM;
    default: return P.tr[i].type == TT_NOTE;
    }
}
static int on(int t) { return E_STEPS.ts[t].on; }
static int tp(int t, int k) { return E_STEPS.ts[t].p[k]; }

static int eff_len(int i)
{
    int L = P.tr[i].len ? P.tr[i].len : 16;
    if (on(TR_SEQ) && scope_ok(TR_SEQ, i) && tp(TR_SEQ, 1) > 0) L = MIN(L, tp(TR_SEQ, 1));
    return L;
}
static int eff_rate(int i)
{
    int rp = RATE_P[P.tr[i].rate % 10];
    if (on(TR_SEQ) && scope_ok(TR_SEQ, i)) {
        static const uint8_t num[5] = {2, 3, 1, 2, 1}, den[5] = {1, 2, 1, 3, 2};   /* x2 x1.5 x1 x0.67 x0.5 the step length */
        int k = tp(TR_SEQ, 0);
        rp = rp * num[k] / den[k];
    }
    return MAX(rp, 4);
}
/* where counter c lands, by direction */
static int position(int i, uint32_t c, int L, int *loop)
{
    int dir = P.tr[i].dir;
    switch (dir) {
    case DIR_BACK: *loop = (int)(c / (uint32_t)L); return L - 1 - (int)(c % (uint32_t)L);
    case DIR_PING: { uint32_t per = 2u * (uint32_t)L, k = c % per; *loop = (int)(c / per); return k < (uint32_t)L ? (int)k : (int)(per - 1 - k); }
    case DIR_PEND: { if (L < 2) { *loop = (int)c; return 0; }
        uint32_t per = 2u * (uint32_t)L - 2, k = c % per; *loop = (int)(c / per); return k < (uint32_t)L ? (int)k : (int)(per - k); }
    case DIR_RAND: *loop = (int)(c / (uint32_t)L); return (int)(hash4(i, c, seed, 7) % (uint32_t)L);
    case DIR_DRUNK: *loop = (int)(c / (uint32_t)L);
        drunk[i] = ((drunk[i] + (int)(hash4(i, c, seed, 9) % 3) - 1) % L + L) % L;
        return drunk[i];
    default: *loop = (int)(c / (uint32_t)L); return (int)(c % (uint32_t)L);
    }
}
/* the step that sounds at display position pos (rotation and retrograde) */
static int map_src(int i, int pos, int L, int loop)
{
    if (on(TR_SEL) && scope_ok(TR_SEL, i)) {
        int r = tp(TR_SEL, 1) + (i == sel ? tp(TR_SEL, 0) : 0);
        pos = ((pos - r) % L + L) % L;
    }
    if (on(TR_GLO) && scope_ok(TR_GLO, i) && tp(TR_GLO, 0) != 1) {
        int every = tp(TR_GLO, 2);
        if (!every || (loop / every) % 2 == 1) pos = L - 1 - pos;
    }
    return pos;
}
static int cond_ok(int c, int loop, int fill)
{
    switch (c) {
    case 0: return 1;
    case 1: return loop % 2 == 0; case 2: return loop % 2 == 1;
    case 3: return loop % 3 == 0; case 4: return loop % 3 == 1; case 5: return loop % 3 == 2;
    case 6: return loop % 4 == 0; case 7: return loop % 4 == 1; case 8: return loop % 4 == 2; case 9: return loop % 4 == 3;
    case 10: return fill; case 11: return !fill;
    case 12: return loop == 0; case 13: return loop != 0;
    default: return 1;
    }
}
static int lfo(int wave, uint32_t c, int period, uint32_t salt)
{
    int ph = (int)(c % (uint32_t)period) * 256 / period;    /* 0..255 */
    switch (wave) {
    case 0: { int x = ph < 128 ? ph : 255 - ph; int y = x * 2 - 128; return y * (256 - (y < 0 ? -y : y)) / 128; }   /* sine-ish */
    case 1: return ph < 128 ? ph * 2 - 128 : 383 - ph * 2;
    case 2: return ph < 128 ? 127 : -127;
    default: return (int)(hash4(c / (uint32_t)period, salt, 3, 4) % 255) - 127;
    }
}
static int chord_build(int n, int type, int *out)
{
    int k = 0;
    out[k++] = n;
    switch (type) {
    case 1: out[k++] = scale_step(H.key, H.scale, n, 2); out[k++] = scale_step(H.key, H.scale, n, 4); break;
    case 2: out[k++] = scale_step(H.key, H.scale, n, 2); out[k++] = scale_step(H.key, H.scale, n, 4);
        out[k++] = scale_step(H.key, H.scale, n, 6); break;
    case 3: out[k++] = n + 7; break;
    case 4: out[k++] = n + 12; break;
    case 5: out[k++] = n + 5; out[k++] = n + 7; break;
    case 6: out[k++] = n + 2; out[k++] = n + 7; break;
    case 7: for (int d = 2; d <= 8; d += 2) out[k++] = scale_step(H.key, H.scale, n, d); break;
    }
    return k;
}

/* ------------------------------------------------------------------ playing --- */
static int any_solo(void)
{
    for (int i = 0; i < NTR; i++)
        if (P.tr[i].solo) return 1;
    return 0;
}
static void play_step(int i, uint32_t at0, uint32_t c, int rp)
{
    Track *tr = &P.tr[i];
    if (tr->mute || (any_solo() && !tr->solo)) return;
    int L = eff_len(i), loop;
    uint32_t ce = c;
    int rep = 0;
    if (on(TR_FX)) {                                 /* stutter: repeat the window that started when it went on */
        uint32_t size = (uint32_t)tp(TR_FX, 0);
        if (c >= st_c0[i]) { rep = (int)((c - st_c0[i]) / size); ce = st_c0[i] + (c - st_c0[i]) % size; }
    }
    int pos = position(i, ce, L, &loop);
    last_pos[i] = pos;
    last_ms[i] = now_ms;
    int src = map_src(i, pos, L, loop);
    Step s = P.st[i][src];
    int fill = fill_held || on(TR_SEQ) * 0;
    uint32_t mseed = on(TR_EDIT) && tp(TR_EDIT, 3) ? 0 : (uint32_t)loop;
    int mut = on(TR_EDIT) && scope_ok(TR_EDIT, i);
    if (mut) {
        int dens = tp(TR_EDIT, 2);
        uint32_t h = hash4(i, src, mseed, seed);
        if (!(s.flags & SF_ON) && dens > 0 && (int)(h % 100) < dens) { s.flags |= SF_ON; s.vel = 60; }
        else if ((s.flags & SF_ON) && dens < 0 && (int)(h % 100) < -dens) s.flags &= ~SF_ON;
    }
    if (!(s.flags & SF_ON)) return;
    if (!cond_ok(S_COND(&s), loop, fill)) return;
    int chance = s.chance;
    int wob = on(TR_LFO) ? lfo(tp(TR_LFO, 3), c, tp(TR_LFO, 1), (uint32_t)i) * tp(TR_LFO, 2) / 100 : 0;   /* -127..127 */
    int wt = on(TR_LFO) ? tp(TR_LFO, 0) : -1;
    if (wt == 3) chance = CLAMP(chance + wob * 100 / 127, 0, 100);
    if (chance < 100 && (int)(hash4(i, src, (uint32_t)loop, seed ^ 0xABCDu) % 100) >= chance) return;

    int v = s.vel;
    if (s.flags & SF_ACC) v += 25;
    v = v * tr->vel / 100;
    if (on(TR_ENV) && scope_ok(TR_ENV, i)) {         /* dynamics: a shape across the loop */
        int amt = tp(TR_ENV, 1), sh = tp(TR_ENV, 0), x = pos * 100 / MAX(1, L - 1), k;
        switch (sh) {
        case 0: k = x; break;                        /* crescendo */
        case 1: k = 100 - x; break;                  /* diminuendo */
        case 2: k = 100 - (x > 50 ? x - 50 : 50 - x) * 2; break;   /* swell */
        default: k = (pos % 4 == 0) ? 100 : 30; break;            /* accents on the beat */
        }
        v = v * (100 - amt + amt * k / 100) / 100;
        int hz = tp(TR_ENV, 2);
        if (hz) v += (int)(hash4(i, c, 11, seed) % (uint32_t)(2 * hz + 1)) - hz;
    }
    if (wt == 1) v += wob / 3;
    if (rep && on(TR_FX)) v = v * MAX(10, 100 - tp(TR_FX, 3) * rep / 4) / 100;
    v = CLAMP(v, 1, 127);

    int push = s.push;
    if (on(TR_SEL) && scope_ok(TR_SEL, i)) push += tp(TR_SEL, 2);
    if (on(TR_ENV) && scope_ok(TR_ENV, i) && tp(TR_ENV, 2)) push += (int)(hash4(i, c, 13, seed) % 5) - 2;
    int sw = tr->swing ? tr->swing : T.swing;
    if (on(TR_SEQ) && scope_ok(TR_SEQ, i)) sw = MAX(sw, tp(TR_SEQ, 2));
    uint32_t at = rp == P16 ? swing_at(at0, sw) : at0;
    at = (uint32_t)((int32_t)at + push);
    uint32_t now = clock_gen();
    if ((int32_t)(at - now) < 0) at = now;

    uint32_t len = (uint32_t)s.len * (uint32_t)rp / 8u * tr->gate / 100u;
    if (on(TR_ENV) && scope_ok(TR_ENV, i)) len = len * (uint32_t)(100 + tp(TR_ENV, 3)) / 100u;
    if (wt == 2) len = len * (uint32_t)(100 + wob * 70 / 127) / 100u;
    if (s.flags & SF_SLIDE) len += (uint32_t)rp / 3u;
    if (len < 3) len = 3;

    int rolls = S_ROLL(&s), climb = 0, ramp = 0;
    if (on(TR_ARP) && scope_ok(TR_ARP, i) && (int)(hash4(i, c, 17, seed) % 100) < tp(TR_ARP, 1)) {
        rolls = MAX(rolls, tp(TR_ARP, 0));
        ramp = tp(TR_ARP, 2);
        climb = tp(TR_ARP, 3);
    }
    if (rep && on(TR_FX)) rolls = MAX(rolls, tp(TR_FX, 1));

    int note = s.note;
    if (tr->type == TT_NOTE) {
        note += tr->transpose;
        if (rep && on(TR_FX)) note += tp(TR_FX, 2) * rep;
        if (wt == 0) note = scale_step(H.key, H.scale, note, wob * 4 / 127);
        if (mut && (int)(hash4(i, src, mseed, seed ^ 0x55u) % 100) < tp(TR_EDIT, 0)) {
            int r = tp(TR_EDIT, 1);
            note = scale_step(H.key, H.scale, note, (int)(hash4(i, src, mseed, 21) % (uint32_t)(2 * r + 1)) - r);
        }
        if (on(TR_GLO) && scope_ok(TR_GLO, i) && tp(TR_GLO, 0) >= 1) {
            int every = tp(TR_GLO, 2);
            if (!every || (loop / every) % 2 == 1) note = 2 * tp(TR_GLO, 1) - note;
        }
        if (tr->lock || on(TR_GLO) || wt == 0) note = scale_snap(H.key, H.scale, note);
    }
    if (wt == 4 && tr->cc < 128) out_cc(tr->part, tr->cc, CLAMP(64 + wob / 2, 0, 127), at);
    else if (tr->cc < 128 && s.cc < 128) out_cc(tr->part, tr->cc, s.cc, at);

    uint32_t sub = (uint32_t)rp / (uint32_t)rolls;
    for (int r = 0; r < rolls; r++) {
        int vr = CLAMP(v + (rolls > 1 ? ramp * (r * 2 - (rolls - 1)) / MAX(1, rolls - 1) : 0), 1, 127);
        uint32_t ar = at + sub * (uint32_t)r, lr = rolls > 1 ? MAX(3u, sub * 3 / 4) : len;
        if (tr->type == TT_DRUM) {
            out_drum(note % NDV, vr, ar, lr);
        } else {
            int ns[8], k = chord_build(note + climb * r, S_CHORD(&s), ns);
            for (int j = 0; j < k; j++) out_note(tr->part, ns[j], vr, ar, lr);
        }
    }
}

static void steps_start(void)
{
    uint32_t g = clock_gen();
    for (int i = 0; i < NTR; i++) { next_at[i] = g; cnt[i] = 0; drunk[i] = 0; last_pos[i] = -1; }
}
static void steps_stop(void)
{
    for (int i = 0; i < NTR; i++) last_pos[i] = -1;
}
static void steps_pulse(uint32_t p)
{
    uint32_t look = p + 12;                          /* 12 pulses early, so a step can be pulled earlier */
    for (int i = 0; i < NTR; i++) {
        int guard = 0;
        while ((int32_t)(next_at[i] - look) <= 0 && guard++ < 8) {
            int rp = eff_rate(i);
            play_step(i, next_at[i], cnt[i], rp);
            next_at[i] += (uint32_t)rp;
            cnt[i]++;
        }
    }
}

/* ------------------------------------------------------------------ trick events --- */
static void bake(int t)
{
    for (int i = 0; i < NTR; i++) {
        if (t == TR_SEL && scope_ok(t, i)) {
            int L = P.tr[i].len, r = tp(TR_SEL, 1) + (i == sel ? tp(TR_SEL, 0) : 0);
            Step tmp[NST];
            for (int s = 0; s < L; s++) tmp[s] = P.st[i][((s - r) % L + L) % L];
            memcpy(P.st[i], tmp, sizeof(Step) * (size_t)L);
        }
        if (t == TR_GLO && scope_ok(t, i)) {
            int L = P.tr[i].len;
            if (tp(TR_GLO, 0) != 1)
                for (int s = 0; s < L / 2; s++) { Step x = P.st[i][s]; P.st[i][s] = P.st[i][L - 1 - s]; P.st[i][L - 1 - s] = x; }
            if (tp(TR_GLO, 0) >= 1 && P.tr[i].type == TT_NOTE)
                for (int s = 0; s < L; s++) P.st[i][s].note = (uint8_t)CLAMP(scale_snap(H.key, H.scale, 2 * tp(TR_GLO, 1) - P.st[i][s].note), 0, 127);
        }
        if (t == TR_SEQ && scope_ok(t, i)) {
            static const int8_t d[5] = {2, 1, 0, -1, -2};
            P.tr[i].rate = (uint8_t)CLAMP(P.tr[i].rate + d[tp(TR_SEQ, 0)], 0, 9);
            if (tp(TR_SEQ, 1)) P.tr[i].len = (uint8_t)MIN(P.tr[i].len, tp(TR_SEQ, 1));
        }
        if (t == TR_ENV && scope_ok(t, i)) {
            int L = P.tr[i].len, amt = tp(TR_ENV, 1), sh = tp(TR_ENV, 0);
            for (int s = 0; s < L; s++) {
                int x = s * 100 / MAX(1, L - 1), k = sh == 0 ? x : sh == 1 ? 100 - x : sh == 2 ? 100 - (x > 50 ? x - 50 : 50 - x) * 2 : (s % 4 ? 30 : 100);
                P.st[i][s].vel = (uint8_t)CLAMP(P.st[i][s].vel * (100 - amt + amt * k / 100) / 100, 1, 127);
            }
        }
        if (t == TR_EDIT && scope_ok(t, i) && P.tr[i].type == TT_NOTE) {
            int L = P.tr[i].len, r = tp(TR_EDIT, 1);
            for (int s = 0; s < L; s++)
                if ((int)(hash4(i, s, 0, seed ^ 0x55u) % 100) < tp(TR_EDIT, 0))
                    P.st[i][s].note = (uint8_t)CLAMP(scale_step(H.key, H.scale, P.st[i][s].note, (int)(hash4(i, s, 0, 21) % (uint32_t)(2 * r + 1)) - r), 0, 127);
        }
    }
    E_STEPS.ts[t].on = 0;
    E_STEPS.ts[t].was = 0;
    toast(NN("BAKED IN", "COMMITTED"), NN(TRICKS[t].normal, TRICKS[t].nerd));
}
static void steps_trick(int t, int ev)
{
    if (t == TR_FX && (ev == TEV_PRESS || ev == TEV_TAP) && E_STEPS.ts[t].on)
        for (int i = 0; i < NTR; i++) st_c0[i] = cnt[i];
    if (t == TR_EDIT && ev == TEV_PRESS && !tp(TR_EDIT, 3)) seed = rnd();
    if (ev == TEV_COMMIT) {
        if (t == TR_SEL || t == TR_GLO || t == TR_SEQ || t == TR_ENV || t == TR_EDIT) bake(t);
        else toast(NN("LIVE ONLY", "NOT COMMITTABLE"), NN(TRICKS[t].normal, TRICKS[t].nerd));
    }
}

/* ------------------------------------------------------------------ editing --- */
static void edit_held(int k, int d)
{
    for (int b = 0; b < 16; b++) {
        if (!(held_steps & BIT(b))) continue;
        int s = page * 16 + b;
        Step *st = &P.st[sel][s];
        Track *tr = &P.tr[sel];
        st->flags |= SF_ON;
        int v;
        switch (kpage * 4 + k) {
        case 0: v = st->note; enc_add(&v, d, 0, tr->type == TT_DRUM ? NDV - 1 : 127); st->note = (uint8_t)v;
            if (tr->type == TT_DRUM) out_live_drum(v, 100); else { out_live_on(tr->part, v, st->vel); out_live_off(tr->part, v); }
            break;
        case 1: v = st->vel; enc_add(&v, enc_accel(d) * 2, 1, 127); st->vel = (uint8_t)v; break;
        case 2: v = st->len; enc_add(&v, d, 1, 128); st->len = (uint8_t)v; break;
        case 3: v = st->chance; enc_add(&v, enc_accel(d) * 2, 0, 100); st->chance = (uint8_t)v; break;
        case 4: v = S_ROLL(st); enc_add(&v, d, 1, 8); st->flags = (uint8_t)((st->flags & 7) | ((v - 1) << 3)); break;
        case 5: v = st->push; enc_add(&v, d, -12, 12); st->push = (int8_t)v; break;
        case 6: v = S_COND(st); enc_add(&v, d, 0, 13); st->cond = (uint8_t)((st->cond & 0xE0) | v); break;
        case 7: v = S_CHORD(st); enc_add(&v, d, 0, 7); st->cond = (uint8_t)((st->cond & 31) | (v << 5)); break;
        case 8: v = st->cc > 127 ? -1 : st->cc; enc_add(&v, enc_accel(d) * 2, -1, 127); st->cc = (uint8_t)(v < 0 ? 255 : v); break;
        case 9: if (d) st->flags = (uint8_t)(d > 0 ? st->flags | SF_ACC : st->flags & ~SF_ACC); break;
        case 10: if (d) st->flags = (uint8_t)(d > 0 ? st->flags | SF_SLIDE : st->flags & ~SF_SLIDE); break;
        case 11: if (tr->type == TT_NOTE) { v = st->note; enc_add(&v, d * 12, 0, 127); st->note = (uint8_t)v; } break;
        }
    }
    held_edited = 1;
}
static void euclid(int i)
{
    Track *t = &P.tr[i];
    int n = t->len, k = MIN(t->ek, n), r = t->er;
    for (int s = 0; s < n; s++) {
        int hit = k && ((s + r) * k) % n < k;
        if (hit) P.st[i][s].flags |= SF_ON; else P.st[i][s].flags &= ~SF_ON;
    }
}
static void edit_track(int k, int d)
{
    Track *t = &P.tr[sel];
    int v;
    switch (kpage * 4 + k) {
    case 0: v = t->len; enc_add(&v, d, 1, NST); t->len = (uint8_t)v; break;
    case 1: v = t->rate; enc_add(&v, d, 0, 9); t->rate = (uint8_t)v; break;
    case 2: v = t->swing ? t->swing : 49; enc_add(&v, d, 49, 75); t->swing = (uint8_t)(v == 49 ? 0 : v); break;
    case 3: v = t->transpose; enc_add(&v, d, -24, 24); t->transpose = (int8_t)v; break;
    case 4: v = t->dir; enc_wrap(&v, d, NDIR); t->dir = (uint8_t)v; break;
    case 5: v = t->ek; enc_add(&v, d, 0, t->len); t->ek = (uint8_t)v; euclid(sel); break;
    case 6: v = t->er; enc_wrap(&v, d, MAX(1, t->len)); t->er = (uint8_t)v; euclid(sel); break;
    case 7: t->lock = d > 0; break;
    case 8: v = t->part; enc_wrap(&v, d, NPARTS); t->part = (uint8_t)v;
        t->type = t->part == PART_DRUMS ? TT_DRUM : TT_NOTE; break;
    case 9:
        if (t->type == TT_DRUM) {
            v = t->voice; enc_wrap(&v, d, NDV); t->voice = (uint8_t)v;
            for (int s = 0; s < NST; s++) P.st[sel][s].note = (uint8_t)v;    /* the track's voice */
            out_live_drum(v, 100);
        } else {
            v = t->cc > 127 ? -1 : t->cc; enc_add(&v, enc_accel(d), -1, 127); t->cc = (uint8_t)(v < 0 ? 255 : v);
        }
        break;
    case 10: v = t->vel; enc_add(&v, d * 5, 10, 200); t->vel = (uint8_t)v; break;
    case 11: v = t->gate; enc_add(&v, d * 5, 10, 200); t->gate = (uint8_t)v; break;
    }
}

/* the step under the playhead of the selected track right now, for live recording */
static int rec_step_now(void)
{
    int L = eff_len(sel), rp = eff_rate(sel);
    if (last_pos[sel] < 0) return 0;
    uint32_t since = clock_now() - (next_at[sel] - (uint32_t)rp);   /* pulses into the current step */
    int pos = last_pos[sel];
    if ((int32_t)since > rp / 2) pos = (pos + 1) % L;              /* late in the step: the next one */
    return pos;
}

static void steps_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    (void)released;
    if (in->enc[E_SELECT]) { enc_wrap(&sel, in->enc[E_SELECT], NTR); held_steps = 0; }
    if (in->enc[E_ALGO]) enc_wrap(&view, in->enc[E_ALGO], 3);
    if (in->enc[E_PRESET]) enc_wrap(&kpage, in->enc[E_PRESET], 3);
    if (pressed & BIT(B_REC)) {
        rec = !rec;
        rec_cursor = page * 16;
        toast(rec ? NN("RECORDING", "REC ARMED") : NN("REC OFF", "REC DISARMED"), rec ? (T.running ? "play the keys" : "step entry: keys") : "");
    }
    if (pressed & BIT(B_OCTDN)) { if (rec) rec_oct = MAX(-3, rec_oct - 1); else page = MAX(0, page - 1); }
    if (pressed & BIT(B_OCTUP)) { if (rec) rec_oct = MIN(3, rec_oct + 1); else page = MIN(3, page + 1); }

    static int8_t rec_part[NKEYS], rec_note[NKEYS];   /* what each key sounded, so its release closes exactly that */
    static uint32_t rec_sounding;
    for (int k = 0; k < NKEYS; k++)                  /* releases first, armed or not, whatever track is selected now */
        if ((kup & BIT(k)) && (rec_sounding & BIT(k))) { out_live_off(rec_part[k], rec_note[k]); rec_sounding &= ~BIT(k); }
    if (rec) {                                       /* every key is a note into the selected track */
        Track *t = &P.tr[sel];
        for (int k = 0; k < NKEYS; k++) {
            if (kdown & BIT(k)) {
                int n = KEY_NOTE0 + k + rec_oct * 12, v = S.key_vel_fixed ? S.key_vel : in->vel[k];
                int s = T.running ? rec_step_now() : rec_cursor;
                Step *st = &P.st[sel][s % NST];
                if (t->type == TT_DRUM) { out_live_drum(t->voice, v); st->note = t->voice; }
                else {
                    if (rec_sounding & BIT(k)) out_live_off(rec_part[k], rec_note[k]);
                    out_live_on(t->part, n, v);
                    rec_part[k] = (int8_t)t->part; rec_note[k] = (int8_t)n; rec_sounding |= BIT(k);
                    if ((st->flags & SF_ON) && !T.running && (in->keys & ~BIT(k))) {   /* a second key held: make a chord */
                        int iv = n - st->note;
                        st->cond = (uint8_t)((st->cond & 31) | ((iv == 7 ? 3 : iv == 12 ? 4 : iv == 5 ? 5 : iv == 2 ? 6 : 1) << 5));
                    } else {
                        st->note = (uint8_t)n;
                        st->cond &= 31;
                    }
                }
                st->flags |= SF_ON;
                st->vel = (uint8_t)v;
            }
            if (kup & BIT(k)) {
                if (!T.running && !(in->keys)) { rec_cursor = (rec_cursor + 1) % MAX(1, t->len); page = rec_cursor / 16; }
            }
        }
    } else {
        for (int k = 0; k < NKEYS; k++) {
            int w = white_index(k), b = black_index(k);
            if (w >= 0) {
                if (kdown & BIT(k)) { held_steps |= BIT(w); held_edited = 0; }
                if (kup & BIT(k)) {
                    if (!held_edited) P.st[sel][page * 16 + w].flags ^= SF_ON;
                    held_steps &= ~BIT(w);
                    if (!held_steps) held_edited = 0;
                }
            }
            if (b >= 0) {
                if (b == 8) mute_mod = (in->keys >> k) & 1;
                if (b == 9) solo_mod = (in->keys >> k) & 1;
                if (b == 10) fill_held = (in->keys >> k) & 1;
                if (b < 8 && (kdown & BIT(k))) {
                    if (mute_mod) { P.tr[b].mute ^= 1; if (P.tr[b].mute) out_release_part(P.tr[b].part); }
                    else if (solo_mod) P.tr[b].solo ^= 1;
                    else { sel = b; held_steps = 0; }
                }
            }
        }
    }
    for (int k = 0; k < 4; k++) {
        int d = in->enc[E_K1 + k];
        if (!d) continue;
        if (held_steps) edit_held(k, d);
        else edit_track(k, d);
    }
}

static void steps_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    Track *t = &P.tr[sel];
    char b[12];
    kb->color = theme_track_color(sel);
    if (held_steps) {
        int s = page * 16 + __builtin_ctz(held_steps);
        Step *st = &P.st[sel][s];
        switch (kpage) {
        case 0:
            if (t->type == TT_DRUM) ui_knob_val(kb, 0, NN("DRUM", "VOICE"), DV_NAME[st->note % NDV], st->note * 100 / NDV);
            else { note_name(st->note, H.key, b, 1); ui_knob_val(kb, 0, "NOTE", b, st->note * 100 / 127); }
            ui_knob_int(kb, 1, NN("STRENGTH", "VELOCITY"), st->vel, 0, 127);
            s4_fmt(b, 12, "%d/8", st->len);
            ui_knob_val(kb, 2, NN("LENGTH", "GATE"), b, st->len * 100 / 128);
            s4_fmt(b, 12, "%d%%", st->chance);
            ui_knob_val(kb, 3, NN("CHANCE", "PROB"), b, st->chance);
            break;
        case 1:
            ui_knob_int(kb, 0, NN("ROLL", "RATCHET"), S_ROLL(st), 1, 8);
            ui_knob_int(kb, 1, NN("PUSH", "MICRO"), st->push, -12, 12);
            ui_knob_val(kb, 2, NN("WHEN", "CONDITION"), COND_N[S_COND(st)], S_COND(st) * 100 / 13);
            ui_knob_val(kb, 3, "CHORD", CHORD_N[S_CHORD(st)][S.nerd], S_CHORD(st) * 100 / 7);
            break;
        default:
            if (st->cc > 127) ui_knob_val(kb, 0, "CC VAL", "-", 0); else ui_knob_int(kb, 0, "CC VAL", st->cc, 0, 127);
            ui_knob_val(kb, 1, "ACCENT", st->flags & SF_ACC ? "ON" : "OFF", st->flags & SF_ACC ? 100 : 0);
            ui_knob_val(kb, 2, "SLIDE", st->flags & SF_SLIDE ? "ON" : "OFF", st->flags & SF_SLIDE ? 100 : 0);
            note_name(st->note, H.key, b, 1);
            ui_knob_val(kb, 3, "OCTAVE", b, st->note * 100 / 127);
            break;
        }
        return;
    }
    switch (kpage) {
    case 0:
        ui_knob_int(kb, 0, NN("LOOP", "LENGTH"), t->len, 1, NST);
        ui_knob_val(kb, 1, "RATE", RATE_N[t->rate % 10], t->rate * 100 / 9);
        if (t->swing) ui_knob_int(kb, 2, "SWING", t->swing, 50, 75); else ui_knob_val(kb, 2, "SWING", "GLOBAL", 0);
        ui_knob_int(kb, 3, NN("SHIFT", "TRANSPOSE"), t->transpose, -24, 24);
        break;
    case 1:
        ui_knob_val(kb, 0, NN("WAY", "DIRECTION"), DIR_N[t->dir][S.nerd], t->dir * 100 / 5);
        ui_knob_int(kb, 1, NN("HITS", "EUCLID K"), t->ek, 0, t->len);
        ui_knob_int(kb, 2, NN("TURN", "EUCLID R"), t->er, 0, t->len);
        ui_knob_val(kb, 3, NN("IN KEY", "SCALE LOCK"), t->lock ? "ON" : "OFF", t->lock * 100);
        break;
    default:
        ui_knob_val(kb, 0, "PART", PART_NAME[t->part], t->part * 100 / 7);
        if (t->type == TT_DRUM) ui_knob_val(kb, 1, NN("DRUM", "VOICE"), DV_NAME[t->voice], t->voice * 100 / NDV);
        else if (t->cc > 127) ui_knob_val(kb, 1, "CC LANE", "OFF", 0);
        else ui_knob_int(kb, 1, "CC LANE", t->cc, 0, 127);
        s4_fmt(b, 12, "%d%%", t->vel);
        ui_knob_val(kb, 2, NN("STRENGTH", "VEL %"), b, t->vel / 2);
        s4_fmt(b, 12, "%d%%", t->gate);
        ui_knob_val(kb, 3, NN("LENGTH", "GATE %"), b, t->gate / 2);
        break;
    }
}

/* ------------------------------------------------------------------ drawing --- */
static const char *track_name(int i, char *b)
{
    Track *t = &P.tr[i];
    if (t->type == TT_DRUM) s4_fmt(b, 16, "%d %s", i + 1, DV_NAME[t->voice]);
    else s4_fmt(b, 16, "%d %s", i + 1, PART_NAME[t->part]);
    return b;
}
static int disp_src(int i, int pos)                  /* what the grid shows at a position: the live result */
{
    int L = eff_len(i);
    if (pos >= L) return pos;
    return map_src(i, pos, L, 1);
}
static int playing_now(int i, int pos) { return T.running && last_pos[i] == pos && now_ms - last_ms[i] < 400; }

static void cell(int x, int y, int w, int h, const Step *st, uint16_t c, int in_loop, int play, int held)
{
    if (!in_loop) { gfx_round(x, y, w, h, 3, TH->cell_line, 60); return; }
    if (st->flags & SF_ON) {
        int v = st->vel;
        uint16_t body = mix565(lighten(c, 120), c, v * 2);
        int a = 120 + st->chance * 135 / 100;
        gfx_round_grad(x, y, w, h, 3, lighten(body, 80), body, a);
        gfx_round(x + 1, y + 1, w - 2, h / 3, 2, WHITE, 110);
        if (st->flags & SF_ACC) gfx_circle(x + w / 2, y + h - 4, 1, WHITE, 255);
        if (S_ROLL(st) > 1) for (int r = 0; r < MIN(S_ROLL(st), 4); r++) gfx_fill(x + 2 + r * 2, y + h - 2, 1, 1, WHITE);
        if (S_CHORD(st)) gfx_fill(x + w - 3, y + 2, 2, 2, WHITE);
    } else {
        gfx_round(x, y, w, h, 3, TH->cell, TH->dark ? 160 : 200);
        gfx_round_line(x, y, w, h, 3, TH->cell_line, 120);
    }
    if (play) { gfx_round_line(x - 1, y - 1, w + 2, h + 2, 4, TH->play, 255); gfx_round(x, y, w, h, 3, TH->play, 70); }
    if (held) gfx_round_line(x - 1, y - 1, w + 2, h + 2, 4, WHITE, 255);
}

static void draw_header(void)
{
    if (!gfx_rows(CY, 16)) return;
    char b[20], info[24];
    uint16_t c = theme_track_color(sel);
    int x = 4 + ui_chip(4, CY + 1, track_name(sel, b), c, 1);
    Track *t = &P.tr[sel];
    s4_fmt(info, 24, "%d " CH_TIMES " %s", t->len, RATE_N[t->rate % 10]);
    gfx_text(x + 4, CY + 4, info, 1, TH->text);
    static const char *const VN[3][2] = {{"ALL", "GRID 8x16"}, {"ONE", "TRACK 64"}, {"PIANO", "ROLL"}};
    if (rec) { gfx_circle(158, CY + 7, 5, RGB(255, 40, 60), 255); gfx_text(166, CY + 4, "REC", 1, RGB(230, 30, 50)); }
    else gfx_text_r(196, CY + 4, VN[view][S.nerd], 1, TH->dim);
    ui_dots(220, CY + 7, 4, page, c);
}

static void draw_grid(void)
{
    int y0 = CY + 18;
    for (int i = 0; i < NTR; i++) {
        int y = y0 + i * 20;
        if (!gfx_rows(y, 20)) continue;
        Track *t = &P.tr[i];
        uint16_t c = theme_track_color(i);
        int dim = t->mute || (any_solo() && !t->solo);
        gfx_bubble(13, y + 10, i == sel ? 9 : 8, dim ? RGB(150, 150, 160) : c);
        char n[3] = {(char)('1' + i), 0, 0};
        gfx_text_out_c(13, y + 7, n, 1, WHITE, darken(c, 120));
        if (t->solo) gfx_star(22, y + 3, 3, RGB(255, 220, 0), 255);
        int L = eff_len(i);
        for (int s = 0; s < 16; s++) {
            int pos = page * 16 + s, x = 28 + s * 13;
            if (s % 4 == 0 && i == 0 && gfx_rows(y0 - 1, 162)) {}
            int src = disp_src(i, pos);
            cell(x + 1, y + 2, 11, 16, &P.st[i][src % NST], dim ? RGB(150, 150, 165) : c, pos < L, playing_now(i, pos),
                 i == sel && (held_steps & BIT(s)));
        }
        if (i == sel) gfx_round_line(26, y, 212, 20, 5, c, 200);
    }
    /* beat markers */
    if (gfx_rows(y0 + 160, 3))
        for (int s = 0; s < 16; s += 4) gfx_fill(29 + s * 13, y0 + 161, 50, 2, s / 4 % 2 ? TH->beat : TH->accent);
}

static void draw_track(void)
{
    int y0 = CY + 18, L = eff_len(sel);
    uint16_t c = theme_track_color(sel);
    Track *t = &P.tr[sel];
    for (int r = 0; r < 4; r++) {
        int y = y0 + r * 41;
        if (!gfx_rows(y, 41)) continue;
        if (r == page) gfx_round(2, y, 236, 40, 6, c, 50);
        for (int s = 0; s < 16; s++) {
            int pos = r * 16 + s, x = 4 + s * 14 + (s / 4) * 2 - 2;
            const Step *st = &P.st[sel][disp_src(sel, pos) % NST];
            cell(x + 1, y + 3, 12, 34, st, c, pos < L, playing_now(sel, pos), r == page && (held_steps & BIT(s)));
            if ((st->flags & SF_ON) && pos < L) {
                char b[8];
                if (t->type == TT_DRUM) { b[0] = DV_NAME[st->note % NDV][0]; b[1] = 0; }
                else note_name(st->note, H.key, b, 0);
                gfx_text_out(x + 2, y + 6, b, 1, WHITE, darken(c, 120));
                int vh = st->vel * 14 / 127;
                gfx_fill_a(x + 4, y + 34 - vh, 6, vh, WHITE, 140);
            }
        }
    }
}

static void draw_roll(void)
{
    int y0 = CY + 18, h = 160, L = eff_len(sel);
    Track *t = &P.tr[sel];
    uint16_t c = theme_track_color(sel);
    int lo = 127, hi = 0;
    for (int s = 0; s < 16; s++) {
        const Step *st = &P.st[sel][page * 16 + s];
        if (st->flags & SF_ON) { lo = MIN(lo, st->note); hi = MAX(hi, st->note); }
    }
    if (t->type == TT_DRUM) { lo = 0; hi = NDV - 1; }
    else if (lo > hi) { lo = 48; hi = 72; }
    else { int mid = (lo + hi) / 2; lo = MAX(0, MIN(lo, mid - 8)); hi = MIN(127, MAX(hi, lo + 16)); }
    int rows = hi - lo + 1, rh = MAX(4, h / rows);
    ui_panel(2, y0, 236, h);
    for (int n = lo; n <= hi; n++) {
        int y = y0 + h - (n - lo + 1) * rh;
        if (y < y0 || !gfx_rows(y, rh)) continue;
        int black = t->type == TT_NOTE && ((1 << (n % 12)) & 0x54A);
        int in = t->type == TT_NOTE && scale_has(H.key, H.scale, n);
        gfx_fill_a(4, y, 20, rh - 1, black ? RGB(40, 40, 50) : WHITE, 220);
        if (in) gfx_fill_a(26, y, 210, rh - 1, c, 30);
        if (t->type == TT_DRUM && rh >= 9) gfx_text(27, y + (rh - 7) / 2, DV_NAME[n], 1, TH->dim);
        else if (n % 12 == 0 && rh >= 7) { char b[6]; note_name(n, -1, b, 1); gfx_text(5, y + MAX(0, (rh - 7) / 2), b, 1, RGB(60, 60, 70)); }
    }
    for (int s = 0; s < 16; s++) {
        int pos = page * 16 + s, x = 26 + s * 13;
        const Step *st = &P.st[sel][disp_src(sel, pos) % NST];
        if (pos >= L) { gfx_fill_a(x, y0, 13, h, BLACK, 40); continue; }
        if (playing_now(sel, pos)) gfx_fill_a(x, y0, 13, h, TH->play, 50);
        if (!(st->flags & SF_ON)) continue;
        int n = t->type == TT_DRUM ? st->note % NDV : st->note;
        if (n < lo || n > hi) continue;
        int y = y0 + h - (n - lo + 1) * rh, w = MAX(5, st->len * 13 / 8);
        gfx_round_grad(x + 1, y, MIN(w, 236 - x), rh - 1, 2, lighten(c, 80), c, 255);
        if (held_steps & BIT(s)) gfx_round_line(x, y - 1, MIN(w, 236 - x) + 2, rh + 1, 3, WHITE, 255);
    }
}

static void steps_draw(void)
{
    draw_header();
    switch (view) {
    case 1: draw_track(); break;
    case 2: draw_roll(); break;
    default: draw_grid(); break;
    }
}

static void steps_help(const char **l, int *n)
{
    static const char *const H0[] = {"#STEPS", "white keys: steps (hold + knobs: edit)", "black 1-8: track   B9 + track: mute",
        "B10 + track: solo   B11 held: fill", "OCT-/+: page   REC: record the keys", "SELECT track  ALGO view  PRESET knob page",
        "#TRICKS  tap: stays on   hold: while held", "FX stutter  SEL rotate  ENV dynamics", "LFO wobble  EDIT mutate  GLO mirror",
        "ARP rolls  SEQ speed", "hold a trick + knobs: shape it", "hold a trick + SAVE: bake it in"};
    static const char *const H1[] = {"#STEP SEQUENCER", "white: steps (hold + K1-K4: step params)", "black 1-8: track  B9+trk: mute",
        "B10+trk: solo  B11 held: FILL condition", "OCT-/+: page   REC: arm (live / step)", "SELECT track  ALGO view  PRESET param page",
        "#TRICKS  tap: latch   hold: momentary", "FX beat repeat  SEL rotation  ENV cresc.", "LFO modulation  EDIT stochastic var.",
        "GLO retrograde/inversion  ARP ratchet", "SEQ augmentation/diminution", "trick + SAVE: commit to the pattern"};
    const char *const *h = S.nerd ? H1 : H0;
    for (int i = 0; i < 12; i++) l[i] = h[i];
    *n = 12;
}

static void steps_leds(uint32_t *btn, uint32_t *keys)
{
    if (rec) *btn |= BIT(B_REC);
    for (int s = 0; s < 16; s++) {
        int pos = page * 16 + s;
        int lit = (P.st[sel][disp_src(sel, pos) % NST].flags & SF_ON) && pos < eff_len(sel);
        if (playing_now(sel, pos)) lit = !lit;
        if (lit) *keys |= BIT(WHITE_KEY[s]);
    }
    *keys |= BIT(BLACK_KEY[sel]);
}

/* ------------------------------------------------------------------ capture and storage --- */
int seq_capture(const CapEv *ev, int n, uint32_t from, int bars, int mode)
{
    int steps = MIN(NST, bars * 16);
    if (mode == 1) {                                 /* drums: kick T1, snares T2, hats T3, the rest T4 */
        for (int i = 0; i < 4; i++) {
            Track *t = &P.tr[i];
            t->type = TT_DRUM; t->part = PART_DRUMS; t->len = (uint8_t)steps; t->rate = 2; t->dir = DIR_FWD;
            for (int s = 0; s < NST; s++) P.st[i][s].flags &= ~SF_ON;
        }
        P.tr[0].voice = DV_KICK; P.tr[1].voice = DV_SNARE; P.tr[2].voice = DV_CH; P.tr[3].voice = DV_PERC1;
        for (int k = 0; k < n; k++) {
            int v = ev[k].note, tr = v == DV_KICK ? 0 : (v == DV_SNARE || v == DV_GHOST || v == DV_CLAP || v == DV_RIM) ? 1 :
                                      (v == DV_CH || v == DV_OH || v == DV_RIDE) ? 2 : 3;
            int rel = (int)(ev[k].at - from), s = (rel + P16 / 2) / P16;
            if (s < 0 || s >= steps) continue;
            Step *st = &P.st[tr][s];
            *st = (Step){(uint8_t)v, ev[k].vel, 4, 100, SF_ON, (int8_t)CLAMP(rel - s * P16, -12, 12), 0, 255};
        }
        sel = 0;
        return 0;
    }
    int tr = 7;
    for (int i = 4; i < NTR; i++) {
        int empty = 1;
        for (int s = 0; s < NST && empty; s++) empty = !(P.st[i][s].flags & SF_ON);
        if (empty) { tr = i; break; }
    }
    Track *t = &P.tr[tr];
    t->type = TT_NOTE; t->len = (uint8_t)steps; t->rate = 2; t->dir = DIR_FWD; t->transpose = 0; t->lock = 0;
    if (n) t->part = ev[0].part;
    for (int s = 0; s < NST; s++) { P.st[tr][s].flags &= ~SF_ON; P.st[tr][s].cond = 0; }
    for (int k = 0; k < n; k++) {
        int rel = (int)(ev[k].at - from), s = (rel + P16 / 2) / P16;
        if (s < 0 || s >= steps) continue;
        Step *st = &P.st[tr][s];
        if (st->flags & SF_ON) {                     /* a second note on the step: keep it as a chord */
            int iv = ((int)ev[k].note - st->note + 120) % 12;
            if (!S_CHORD(st)) st->cond = (uint8_t)((iv == 7 ? 3 : iv == 0 ? 4 : iv == 5 ? 5 : iv == 2 ? 6 : 1) << 5);
            if (ev[k].note < st->note) st->note = ev[k].note;
            continue;
        }
        *st = (Step){ev[k].note, ev[k].vel, (uint8_t)CLAMP((int)ev[k].len * 8 / P16, 1, 128), 100, SF_ON,
                     (int8_t)CLAMP(rel - s * P16, -12, 12), 0, 255};
    }
    sel = tr;
    return tr;
}

static int steps_save(uint8_t *b, int max)
{
    if (max < (int)sizeof P + 1) return 0;
    b[0] = 1;
    memcpy(b + 1, &P, sizeof P);
    return (int)sizeof P + 1;
}
static void steps_load(const uint8_t *b, int n)
{
    if (n != (int)sizeof P + 1 || b[0] != 1) return;
    memcpy(&P, b + 1, sizeof P);
}
static void steps_init(void) { pattern_default(); for (int i = 0; i < NTR; i++) last_pos[i] = -1; }

Engine E_STEPS = {"STEPS", "STEP SEQUENCER", SRC_SEQ, 0, TRICKS, {{0}}, steps_init, steps_start, steps_stop, steps_pulse, 0,
                  steps_input, steps_knobs, steps_draw, steps_trick, 0, steps_help, steps_save, steps_load, steps_leds};

#ifdef S4A_VIEW
#include "s4a_view.h"
void seq_view(S4ASeqView *v)
{
    memset(v, 0, sizeof *v);
    for (int i = 0; i < NTR; i++) {
        Track *t = &P.tr[i];
        S4ATrackView *o = &v->tr[i];
        o->len = t->len; o->rate = t->rate; o->dir = t->dir; o->part = t->part; o->type = t->type; o->voice = t->voice;
        o->lock = t->lock; o->mute = t->mute; o->solo = t->solo; o->vel = t->vel; o->gate = t->gate;
        o->transpose = t->transpose;
        for (int s = 0; s < NST; s++) {
            Step *st = &P.st[i][s];
            S4AStepView *b = &v->st[i][s];
            b->on = (st->flags & SF_ON) != 0;
            b->note = st->note; b->vel = st->vel; b->chance = st->chance;
            b->roll = (uint8_t)S_ROLL(st); b->chord = S_CHORD(st); b->cond = S_COND(st);
            b->accent = (st->flags & SF_ACC) != 0; b->slide = (st->flags & SF_SLIDE) != 0;
            b->push = st->push;
        }
        v->play_pos[i] = (int8_t)last_pos[i];
        v->play_live[i] = (uint8_t)(T.running && last_pos[i] >= 0 && now_ms - last_ms[i] < 400);
    }
    v->sel = (int8_t)sel; v->page = (int8_t)page; v->view = (int8_t)view; v->kpage = (int8_t)kpage;
    v->running = E_STEPS.running;
    v->pulse = clock_now();
}
void seq_toggle_mute(int track)
{
    if (track < 0 || track >= NTR) return;
    P.tr[track].mute ^= 1;
    if (P.tr[track].mute) out_release_part(P.tr[track].part);
}
void seq_toggle_solo(int track)
{
    if (track < 0 || track >= NTR) return;
    P.tr[track].solo ^= 1;
}
#endif
