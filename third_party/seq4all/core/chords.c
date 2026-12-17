/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * MOODS / HARMONY: 36 progressions in any key, voiced with voice leading, played in a rhythm, with a bass line.
 * Each chord is analysed (function after Riemann / Almada: T Tr SD SDr D, secondary and substitute dominants,
 * modal borrowing) and shown with its colour and face.
 * SONG / HARMONY+MELODY: MOODS + TUNES + bass + the DRUMMER as one band, with CALM / GROOVE / BUILD / DROP. */
#include "s4a.h"
#include "ui.h"

MoodsCfg MC = {11, 1, 2, VOICE_CLOSE, 1, 1, 60};      /* RAVE, sevenths, house stabs, close, 1 bar, roots */

typedef struct { const char *normal, *nerd, *pat; uint8_t len, arp; } Rhythm;
static const Rhythm RHY[] = {
    {"HOLD", "SUSTAIN", "", 0, 0},
    {"PULSE", "QUARTERS", "x...x...x...x...", 3, 0},
    {"HOUSE STABS", "OFFBEAT", "..x...x...x...x.", 1, 0},
    {"REGGAE", "SKANK", "....x.......x...", 1, 0},
    {"GARAGE", "2-STEP", "x..x....x.x.....", 2, 0},
    {"LATIN", "TRESILLO", "x..x..x.x..x..x.", 2, 0},
    {"BOSSA", "BOSSA CLAVE", "x..x..x...x..x..", 2, 0},
    {"STRUM", "STRUM 8THS", "x.x.x.x.x.x.x.x.", 2, 0},
    {"GOSPEL", "GOSPEL", "x.....x.x...x.x.", 2, 0},
    {"TRANCE GATE", "16TH GATE", "xx.xx.xx.xx.xx.x", 1, 0},
    {"DNB STABS", "DNB STABS", "x.........x.....", 2, 0},
    {"UP", "ARP UP", "", 1, 1},
    {"DOWN", "ARP DOWN", "", 1, 2},
    {"UP DOWN", "ARP UP-DOWN", "", 1, 3},
    {"SPARKLE", "ARP RANDOM", "", 1, 4},
};
#define NRHY COUNT(RHY)
static const char *const BASS_N[7][2] = {{"NO BASS", "BASS OFF"}, {"ROOTS", "ROOTS"}, {"BOUNCY", "OCTAVES"}, {"ROOT+5", "ROOT-FIFTH"},
                                         {"WALKING", "WALKING"}, {"HOUSE", "OFFBEAT"}, {"DEEP", "SUSTAINED"}};
static const char *const LEN_N[3] = {CH_HALF " BAR", "1 BAR", "2 BARS"};

/* the chord now */
typedef struct { int8_t root, q, bass; uint8_t fn; char roman[12]; int8_t lift; } Chord;
static Chord cur, nxt;
static int ci = -1;
static uint32_t c_start, c_end;
static int voiced[8], nv, voiced_sus[8], nvs, pushv[8], npush;
static int base_key = 9;
static int pending_lift, jump_to = -1, override_deg = -1, rebuild, hold_active;
static uint16_t mods;                /* black keys held */
static int8_t live_keys_chord[NKEYS];
static int song_on;

/* ------------------------------------------------------------------ tricks --- */
#define TCOL RGB(150, 110, 255)
static const TrickDef MT[NTRICK] = {
    {"SURPRISE", "DECEPTIVE", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {100}, RGB(255, 120, 60)},
    {"SWAP", "SUBSTITUTE", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {100}, RGB(80, 180, 255)},
    {"WAITING", "SUSPENSION 4-3", TK_LATCH, {{"WAIT", "DELAY %"}, {0}, {0}, {0}}, {10}, {90}, {50}, RGB(255, 200, 40)},
    {"SHADOW", "MODAL BORROW", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(100, 90, 200)},
    {"PUSH", "SEC. DOMINANT", TK_LATCH, {{"BEATS", "BEATS"}, {"SPICE", "ALTERED"}, {0}, {0}}, {1, 0}, {4, 1}, {1, 0}, RGB(255, 90, 170)},
    {"LIFT", "MODULATE", TK_ONESHOT, {{"STEP", "SEMITONES"}, {0}, {0}, {0}}, {1}, {5}, {1}, RGB(60, 210, 120)},
    {"RIPPLE", "ARPEGGIO", TK_LATCH, {{"SPEED", "RATE"}, {"WAY", "ORDER"}, {"WIDTH", "OCTAVES"}, {"LENGTH", "GATE"}},
     {0, 0, 1, 10}, {3, 3, 3, 100}, {1, 0, 2, 60}, RGB(255, 150, 200)},
    {"HOLD", "FERMATA", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(0, 200, 230)},
};
static int mt_on(int t)
{
    if (song_on) return (t == TR_ENV || t == TR_EDIT) ? 0 : E_SONG.ts[t].on;   /* SONG's ENV / EDIT are melody tricks */
    return E_MOODS.ts[t].on;
}
static int mt_p(int t, int k) { return song_on ? E_SONG.ts[t].p[k] : E_MOODS.ts[t].p[k]; }

static int is_minor_q(int q) { int t[8]; chord_notes(0, q, t); return t[1] == 3 || q == Q_DIM || q == Q_DIM7 || q == Q_HDIM; }
static int is_dom_q(int q) { return q == Q_DOM7 || q == Q_DOM9 || q == Q_7B9 || q == Q_7S9 || q == Q_DOM13 || q == Q_DOM7B13; }
static int major_ctx(void) { return !scale_has(0, H.scale, 3) || scale_has(0, H.scale, 4); }
/* does a major chord on this root take a flat seventh here? The scale decides: in A minor G-F is a flat 7 (G7) and
 * F-E a major 7 (Fmaj7); a V is dominant even when borrowed (harmonic minor). */
static int ctx_dom(int root, int q)
{
    if (is_minor_q(q)) return 0;
    if ((root - H.key + 12) % 12 == 7) return 1;
    return scale_has(H.key, H.scale, root) && scale_has(H.key, H.scale, (root + 10) % 12) && !scale_has(H.key, H.scale, (root + 11) % 12);
}

/* ------------------------------------------------------------------ building chords --- */
static void apply_mods(Chord *c)
{
    static const uint8_t to_q[11] = {0, Q_DOM7, Q_MAJ7, Q_SUS2, Q_SUS4, Q_ADD9, Q_SIX, Q_DIM, Q_AUG, Q_POW, 0};
    for (int b = 0; b < 10; b++) {
        if (!(mods & BIT(b))) continue;
        if (b == 0) { c->q = is_minor_q(c->q) ? Q_MAJ : Q_MIN; continue; }
        int q = to_q[b];
        if (b == 1 && is_minor_q(c->q)) q = Q_MIN7;
        if (b == 5 && is_minor_q(c->q)) q = Q_MADD9;
        if (b == 6 && is_minor_q(c->q)) q = Q_MIN6;
        c->q = (int8_t)q;
    }
}
static void step_chord(int idx, Chord *c)
{
    const Progression *P = &PROGS[MC.prog];
    const ChordStep *cs = &P->c[idx % P->n];
    c->root = (int8_t)((H.key + cs->root) % 12);
    c->q = (int8_t)cs->q;
    c->bass = (int8_t)(cs->bass >= 0 ? (H.key + cs->bass) % 12 : -1);
    c->lift = 0;
}
static void transform(Chord *c, int salt)
{
    int rel = (c->root - H.key + 12) % 12, minor = is_minor_q(c->q);
    if (mt_on(TR_LFO)) {                             /* SHADOW: borrow from the parallel mode */
        if (major_ctx()) {
            if (rel == 9 && minor) { c->root = (int8_t)((H.key + 8) % 12); c->q = Q_MAJ; }
            else if (rel == 4 && minor) { c->root = (int8_t)((H.key + 3) % 12); c->q = Q_MAJ; }
            else if (rel == 2 && minor) c->q = Q_HDIM;
            else if (!minor && (rel == 0 || rel == 5 || rel == 7)) c->q = is_dom_q(c->q) ? Q_MIN7 : Q_MIN;
        } else {
            if ((rel == 0 || rel == 5 || rel == 7) && minor) c->q = Q_MAJ;
            else if (rel == 8 && !minor) { c->root = (int8_t)((H.key + 9) % 12); c->q = Q_MIN; }
            else if (rel == 3 && !minor) { c->root = (int8_t)((H.key + 4) % 12); c->q = Q_MIN; }
        }
        c->bass = -1;
    }
    if (mt_on(TR_FX) && (int)(rnd_n(100)) < mt_p(TR_FX, 0)) {   /* SURPRISE: a third-related stand-in */
        if (is_minor_q(c->q)) { c->root = (int8_t)((c->root + 8) % 12); c->q = Q_MAJ; }
        else { c->root = (int8_t)((c->root + 9) % 12); c->q = Q_MIN; }
        c->bass = -1;
    }
    if (mt_on(TR_SEL) && (int)(rnd_n(100)) < mt_p(TR_SEL, 0)) {  /* SWAP: tritone or relative substitution */
        if (is_dom_q(c->q)) c->root = (int8_t)((c->root + 6) % 12);
        else if (is_minor_q(c->q)) { c->root = (int8_t)((c->root + 3) % 12); c->q = Q_MAJ; }
        else { c->root = (int8_t)((c->root + 9) % 12); c->q = Q_MIN; }
        c->bass = -1;
    }
    (void)salt;
    if (MC.colour) {
        c->q = (int8_t)quality_color(c->q, MC.colour, ctx_dom(c->root, c->q));
    }
    apply_mods(c);
}
static void degree_chord(int deg, Chord *c)
{
    c->root = (int8_t)(scale_degree_note(H.key, H.scale, deg, 0) % 12);
    c->q = (int8_t)diatonic_quality(H.key, H.scale, deg, MC.colour >= 1 ? 1 : 0);
    if (MC.colour >= 2) c->q = (int8_t)quality_color(c->q, MC.colour, ctx_dom(c->root, c->q));
    c->bass = -1;
    apply_mods(c);
}
static uint32_t chord_pulses(int idx)
{
    static const uint8_t mul_num[3] = {1, 1, 2}, mul_den[3] = {2, 1, 1};
    const Progression *P = &PROGS[MC.prog];
    uint32_t b = P->c[idx % P->n].beats ? P->c[idx % P->n].beats : 4;
    return b * PPQN * mul_num[MC.len % 3] / mul_den[MC.len % 3];
}
static void set_harmony(const Chord *c)
{
    int t[8], n = chord_notes(c->root, c->q, t);
    H.has_chord = 1;
    H.root = c->root;
    H.q = (uint8_t)c->q;
    H.fn = c->fn;
    H.ntones = (uint8_t)n;
    for (int i = 0; i < n; i++) H.tones[i] = (uint8_t)(t[i] % 12);
}
static void voice(const Chord *c, int *out, int *n)
{
    int prev[8];
    memcpy(prev, voiced, sizeof prev);
    *n = voice_chord(c->root, c->q, c->bass, MC.voicing, MC.reg + c->lift, prev, nv, out);
    if (mods & BIT(10) && *n > 1) {                  /* B11: the next inversion */
        out[0] += 12;
        for (int i = 1; i < *n; i++) if (out[i - 1] > out[i]) { int x = out[i]; out[i] = out[i - 1]; out[i - 1] = x; }
    }
}

static void new_chord(uint32_t p, int idx, const Chord *forced)
{
    const Progression *P = &PROGS[MC.prog];
    if (pending_lift) { H.key = (uint8_t)((H.key + pending_lift) % 12); pending_lift = 0; }
    ci = idx % P->n;
    if (forced) cur = *forced;
    else { step_chord(ci, &cur); transform(&cur, (int)p); }
    step_chord(ci + 1, &nxt);
    ChordInfo info;
    chord_analyse(H.key, major_ctx(), cur.root, cur.q, cur.bass, nxt.root, &info);
    cur.fn = info.fn;
    memcpy(cur.roman, info.roman, sizeof cur.roman);
    c_start = p;
    c_end = p + chord_pulses(ci);
    voice(&cur, voiced, &nv);
    Chord sus = cur;
    sus.q = is_dom_q(cur.q) ? Q_7SUS4 : Q_SUS4;
    { int prev[8]; memcpy(prev, voiced, sizeof prev); nvs = voice_chord(sus.root, sus.q, sus.bass, MC.voicing, MC.reg, prev, nv, voiced_sus); }
    Chord pd = {(int8_t)((nxt.root + 7) % 12), (int8_t)(mt_p(TR_EDIT, 1) || is_minor_q(nxt.q) ? Q_7B9 : Q_DOM7), -1, FN_SEC, "", 0};
    { int prev[8]; memcpy(prev, voiced, sizeof prev); npush = voice_chord(pd.root, pd.q, -1, MC.voicing, MC.reg, prev, nv, pushv); }
    set_harmony(&cur);
}

/* ------------------------------------------------------------------ playing --- */
static void play_set(const int *v, int n, int vel, uint32_t at, uint32_t len, int strum)
{
    for (int i = 0; i < n; i++) out_note(PART_CHORDS, v[i], vel, at + (uint32_t)(strum * i), len);
}
static int bass_note(int pc)
{
    int n = 36 + ((pc - 36 % 12) + 12) % 12;
    return n > 45 ? n - 12 : n;
}
static void bass_step(uint32_t p, int s16, int boost)
{
    int root = cur.bass >= 0 ? cur.bass : cur.root, b = bass_note(root), vel = 100 + boost / 5;
    uint32_t pos = p - c_start;
    switch (MC.bass) {
    case 1: if (pos == 0 || s16 % 16 == 0) out_note(PART_BASS, b, vel, p, MIN(c_end - p, (uint32_t)PBAR) - 6); break;
    case 2: if (s16 % 2 == 0) out_note(PART_BASS, b + (s16 % 4 == 2 ? 12 : 0), vel - (s16 % 4 ? 15 : 0), swing_at(p, T.swing), P16 * 3 / 2); break;
    case 3: if (s16 % 4 == 0) out_note(PART_BASS, s16 % 8 == 4 ? b + 7 : b, vel, p, PPQN - 8); break;
    case 4:
        if (s16 % 4 == 0) {                          /* walking: root, a chord tone, a scale step, a leading note into the next root */
            int beat = (int)(pos / PPQN), left = (int)((c_end - p) / PPQN), n;
            int nb = bass_note(nxt.bass >= 0 ? nxt.bass : nxt.root);
            if (beat == 0) n = b;
            else if (left <= 1) n = nb + ((beat & 1) ? -1 : 1);
            else n = beat % 2 ? scale_step(H.key, H.scale, b, 2) : b + 7;
            out_note(PART_BASS, n, vel - 10, p, PPQN - 10);
        }
        break;
    case 5: if (s16 % 4 == 2) out_note(PART_BASS, b, vel, p, P16 + 6); break;
    case 6: if (pos == 0) out_note(PART_BASS, b - 12 < 28 ? b : b - 12, vel, p, c_end - p - 4); break;
    default: break;
    }
}
static void chord_step(uint32_t p, int s16, int boost)
{
    const Rhythm *r = &RHY[MC.rhythm % NRHY];
    uint32_t pos = p - c_start, dur = c_end - c_start;
    int wait = mt_on(TR_ENV) && pos < dur * (uint32_t)mt_p(TR_ENV, 0) / 100u;
    int push = mt_on(TR_EDIT) && c_end - p <= (uint32_t)mt_p(TR_EDIT, 0) * PPQN;
    const int *v = push ? pushv : wait ? voiced_sus : voiced;
    int n = push ? npush : wait ? nvs : nv;
    int vel = 88 + boost / 4;
    if (mt_on(TR_ARP) || r->arp) {                   /* RIPPLE / ARP rhythms */
        static const uint8_t rate[4] = {P16, P16 * 2, P16 * 2 / 3, P16 / 2};
        int rp = mt_on(TR_ARP) ? rate[mt_p(TR_ARP, 0) & 3] : P16, way = mt_on(TR_ARP) ? mt_p(TR_ARP, 1) : r->arp - 1;
        int oct = mt_on(TR_ARP) ? mt_p(TR_ARP, 2) : 2, gate = mt_on(TR_ARP) ? mt_p(TR_ARP, 3) : 60;
        if (pos % (uint32_t)rp != 0 || !n) return;
        int k = (int)(pos / (uint32_t)rp), tot = n * oct, i;
        switch (way) {
        case 1: i = tot - 1 - k % tot; break;
        case 2: { int per = MAX(1, 2 * tot - 2); i = k % per; if (i >= tot) i = per - i; break; }
        case 3: i = (int)rnd_n((uint32_t)tot); break;
        default: i = k % tot; break;
        }
        out_note(PART_CHORDS, v[i % n] + 12 * (i / n), vel - (k % 4 ? 12 : 0), p, (uint32_t)rp * (uint32_t)gate / 100u + 1);
        return;
    }
    if (r->len == 0) {                               /* SUSTAIN: one long chord (two with a suspension) */
        if (pos == 0) {
            if (mt_on(TR_ENV)) {
                uint32_t w = dur * (uint32_t)mt_p(TR_ENV, 0) / 100u;
                play_set(voiced_sus, nvs, vel, p, w - 2, 0);
                play_set(voiced, nv, vel - 8, p + w, dur - w - 4, 0);
            } else {
                play_set(voiced, nv, vel, p, dur - 4, 0);
            }
        }
        if (mt_on(TR_EDIT) && c_end - p == (uint32_t)mt_p(TR_EDIT, 0) * PPQN) play_set(pushv, npush, vel, p, (uint32_t)mt_p(TR_EDIT, 0) * PPQN - 4, 0);
        return;
    }
    const char *pat = r->pat;
    int dense = boost > 70 ? 1 : 0;                  /* late in a build: every 8th */
    if (pat[s16 % 16] == 'x' || (dense && s16 % 2 == 0)) {
        int acc = s16 % 4 == 0 ? 0 : -10;
        play_set(v, n, vel + acc, swing_at(p, T.swing), (uint32_t)r->len * P16 - 3, MC.rhythm == 7 ? 2 : 0);
    }
}

static void gen(uint32_t p, int chords_on, int bass_on, int boost)
{
    if (hold_active) return;
    if (p % P16) return;
    if (ci < 0) new_chord(p, 0, 0);
    if (jump_to >= 0) { new_chord(p, jump_to, 0); jump_to = -1; out_release_part(PART_CHORDS); }
    else if (override_deg >= 0) {
        Chord c;
        if (override_deg == 7) { degree_chord(0, &c); c.lift = 12; } else degree_chord(override_deg, &c);
        uint32_t keep_end = c_end;
        int keep_ci = ci;
        new_chord(p, ci, &c);
        ci = keep_ci;
        c_end = MAX(keep_end, p + PPQN);
        override_deg = -1;
        out_release_part(PART_CHORDS);
    } else if ((int32_t)(p - c_end) >= 0) {
        new_chord(p, mt_on(TR_SEQ) ? ci : ci + 1, 0);
    } else if (rebuild && p % PPQN == 0) {           /* a trick or a colour key changed: re-voice on the beat */
        uint32_t keep = c_end;
        new_chord(p, ci, 0);
        c_end = keep;
        rebuild = 0;
    }
    int s16 = (int)((p - c_start) / P16);
    if (chords_on) chord_step(p, s16, boost);
    if (bass_on) bass_step(p, s16, boost);
}
void moods_reset(uint32_t p) { ci = -1; nv = 0; hold_active = 0; (void)p; }
void moods_gen(uint32_t p, int chords_on, int bass_on, int boost) { gen(p, chords_on, bass_on, boost); }

static void m_start(void) { moods_reset(clock_gen()); }
static void m_stop(void) { ci = -1; H.has_chord = 0; }
static void m_pulse(uint32_t p) { gen(p, 1, 1, 0); }

/* ------------------------------------------------------------------ input --- */
static int8_t key_notes[NKEYS][8];   /* each held key's own chord, so its release closes exactly those notes */
static void live_chord(const Chord *c, int on, int k)
{
    if (on) {
        int v[8], n;
        voice(c, v, &n);
        if (live_keys_chord[k]) for (int i = 0; i < live_keys_chord[k]; i++) out_live_off(PART_CHORDS, key_notes[k][i]);
        for (int i = 0; i < n; i++) { out_live_on(PART_CHORDS, v[i], 100); key_notes[k][i] = (int8_t)v[i]; }
        live_keys_chord[k] = (uint8_t)n;
        memcpy(voiced, v, sizeof v);
        nv = n;
        cur = *c;
        set_harmony(c);
    } else if (live_keys_chord[k]) {
        for (int i = 0; i < live_keys_chord[k]; i++) out_live_off(PART_CHORDS, key_notes[k][i]);
        live_keys_chord[k] = 0;
    }
}
static void keys_harmony(uint32_t kdown, uint32_t kup)
{
    for (int k = 0; k < NKEYS; k++) {
        int w = white_index(k), b = black_index(k);
        if (b >= 0) {
            if (kdown & BIT(k)) { mods |= BIT(b); rebuild = 1; }
            if (kup & BIT(k)) { mods &= ~BIT(b); rebuild = 1; }
            continue;
        }
        if (w < 0) continue;
        if (kdown & BIT(k)) {
            if (w < 8) {
                if (T.running) override_deg = w;
                else { Chord c; if (w == 7) { degree_chord(0, &c); c.lift = 12; } else degree_chord(w, &c); live_chord(&c, 1, k); }
            } else if (w - 8 < PROGS[MC.prog].n) {
                if (T.running) jump_to = w - 8;
                else { Chord c; step_chord(w - 8, &c); transform(&c, 0); live_chord(&c, 1, k); ci = w - 8; }
            }
        }
        if (kup & BIT(k)) live_chord(0, 0, k);
    }
}
static void m_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    int v;
    if (in->enc[E_SELECT]) { v = H.key; enc_wrap(&v, in->enc[E_SELECT], 12); H.key = (uint8_t)v; base_key = v; rebuild = 1; harmony_default_chord(); }
    if (in->enc[E_ALGO]) { v = MC.voicing; enc_wrap(&v, in->enc[E_ALGO], NVOICE); MC.voicing = (uint8_t)v; rebuild = 1; }
    if (in->enc[E_PRESET]) { v = MC.len; enc_add(&v, in->enc[E_PRESET], 0, 2); MC.len = (uint8_t)v; toast(NN("EACH CHORD", "HARMONIC RHYTHM"), LEN_N[MC.len]); }
    if (in->enc[E_K1]) { v = MC.prog; enc_wrap(&v, in->enc[E_K1], NPROG); MC.prog = (uint8_t)v; H.scale = PROGS[v].scale; if (T.running) jump_to = 0; else ci = -1; }
    if (in->enc[E_K2]) { v = MC.colour; enc_add(&v, in->enc[E_K2], 0, 4); MC.colour = (uint8_t)v; rebuild = 1; }
    if (in->enc[E_K3]) { v = MC.rhythm; enc_wrap(&v, in->enc[E_K3], NRHY); MC.rhythm = (uint8_t)v; }
    if (in->enc[E_K4]) { v = MC.reg; enc_add(&v, in->enc[E_K4], 40, 80); MC.reg = (int8_t)v; rebuild = 1; }
    if (pressed & BIT(B_OCTDN)) { v = MC.bass; enc_wrap(&v, -1, 7); MC.bass = (uint8_t)v; out_release_part(PART_BASS); }
    if (pressed & BIT(B_OCTUP)) { v = MC.bass; enc_wrap(&v, 1, 7); MC.bass = (uint8_t)v; out_release_part(PART_BASS); }
    if (pressed & BIT(B_REC)) capture_to_steps(SRC_CHORDS, 0);
    keys_harmony(kdown, kup);
    (void)released;
}
static void m_trick(int t, int ev)
{
    if (ev == TEV_PRESS || ev == TEV_TAP || ev == TEV_RELEASE || ev == TEV_PARAM) rebuild = 1;
    if (t == TR_GLO && ev == TEV_PRESS) { pending_lift = mt_p(TR_GLO, 0); if (!T.running) { H.key = (uint8_t)((H.key + pending_lift) % 12); pending_lift = 0; } }
    if (t == TR_GLO && ev == TEV_RESET) { H.key = (uint8_t)base_key; pending_lift = 0; }
    if (t == TR_SEQ) {
        int on = mt_on(TR_SEQ);
        if (on && !hold_active && T.running && nv) {             /* fermata: the chord rings on */
            out_release_part(PART_CHORDS);
            play_set(voiced, nv, 92, clock_gen(), 64u * PBAR, 0);
            hold_active = 1;
        } else if (!on && hold_active) {
            out_release_part(PART_CHORDS);
            hold_active = 0;
            uint32_t g = clock_gen(), next = (g / PPQN + 1) * PPQN;
            c_end = next;                            /* continue on the next beat */
        }
    }
}

/* ------------------------------------------------------------------ drawing --- */
static void chord_text(const Chord *c, char *out) { chord_symbol(c->root, c->q, c->bass, H.key, out); }
void moods_draw_chord(int y, int big)
{
    int h = big ? 70 : 54;
    if (!gfx_rows(y, h + 4)) return;
    uint16_t fc = FN_COLOR[cur.fn % NFN];
    ui_panel_tint(6, y, 228, h, mix565(TH->glass, fc, 60), 200);
    char sym[24];
    if (ci < 0 && !H.has_chord) s4_strcpy(sym, "-");
    else chord_text(&cur, sym);
    gfx_face(32, y + h / 2, big ? 22 : 17, QUAL[cur.q].face);
    int sc = gfx_text_fit(sym, big ? 4 : 3, 170);
    gfx_text_out(62, y + (big ? 8 : 6), sym, sc, WHITE, darken(fc, 100));
    char fn[28];
    if (S.nerd) s4_fmt(fn, 28, "%s  %s", cur.roman, FN_NERD[cur.fn % NFN]);
    else s4_fmt(fn, 28, "%s " CH_DOT " %s", FN_NORMAL[cur.fn % NFN], QUAL[cur.q].normal);
    ui_chip(62, y + h - 18, fn, fc, 1);
    if (T.running && c_end > c_start) {
        uint32_t now = clock_now();
        int pct = now >= c_end ? 100 : now <= c_start ? 0 : (int)((now - c_start) * 100 / (c_end - c_start));
        ui_meter(176, y + h - 14, 52, 5, pct, fc);
    }
}
static void draw_strip(int y)
{
    const Progression *P = &PROGS[MC.prog];
    int n = P->n, rows = n > 6 ? 2 : 1, per = (n + rows - 1) / rows, w = MIN(56, 228 / per);
    for (int i = 0; i < n; i++) {
        int r = i / per, x = 6 + (i % per) * w + (228 - per * w) / 2, yy = y + r * 26;
        if (!gfx_rows(yy - 3, 28)) continue;
        Chord c;
        step_chord(i, &c);
        if (MC.colour) c.q = (int8_t)quality_color(c.q, MC.colour, ctx_dom(c.root, c.q));
        Chord nx;
        step_chord(i + 1, &nx);
        ChordInfo inf;
        chord_analyse(H.key, major_ctx(), c.root, c.q, c.bass, nx.root, &inf);
        char sym[24];
        chord_text(&c, sym);
        int now = i == ci;
        gfx_pill(x + 1, yy, w - 3, 21, FN_COLOR[inf.fn % NFN], now);
        int sc = gfx_text_fit(sym, 1, w - 7);
        (void)sc;
        gfx_text_out_c(x + w / 2 - 1, yy + 7, sym, 1, WHITE, darken(FN_COLOR[inf.fn % NFN], 110));
        if (now) gfx_ring(x + w / 2 - 1, yy - 3, 2, 2, WHITE, 255);
    }
}
static void m_draw(void)
{
    char sub[24], kn[6];
    note_name(H.key, H.key, kn, 0);
    s4_fmt(sub, 24, "%s %s", kn, NN(SCALES[H.scale].normal, SCALES[H.scale].nerd));
    ui_header(NN(PROGS[MC.prog].normal, PROGS[MC.prog].nerd), sub, TH->accent2);
    moods_draw_chord(CY + 20, 1);
    draw_strip(CY + 98);
    if (gfx_rows(CB - 14, 14)) {
        char b[48];
        s4_fmt(b, 48, "%s " CH_DOT " %s " CH_DOT " %s", NN(RHY[MC.rhythm].normal, RHY[MC.rhythm].nerd), BASS_N[MC.bass][S.nerd],
               VOICE_NAME[MC.voicing][S.nerd]);
        gfx_text_c(120, CB - 11, b, 1, TH->text);
        if (hold_active) gfx_text(8, CB - 11, CH_STOP, 1, TH->accent);
    }
}
static void m_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    static const char *const COL[5][2] = {{"PLAIN", "TRIADS"}, {"SMOOTH", "7THS"}, {"RICH", "9THS"}, {"LUSH", "11/13"}, {"SPICY", "ALTERED"}};
    char b[12];
    kb->color = TH->accent2;
    ui_knob_val(kb, 0, NN("SONG", "CHANGES"), PROGS[MC.prog].normal, MC.prog * 100 / (NPROG - 1));
    ui_knob_val(kb, 1, "COLOUR", COL[MC.colour][S.nerd], MC.colour * 25);
    ui_knob_val(kb, 2, "RHYTHM", NN(RHY[MC.rhythm].normal, RHY[MC.rhythm].nerd), MC.rhythm * 100 / (NRHY - 1));
    note_name(MC.reg, -1, b, 1);
    ui_knob_val(kb, 3, NN("HEIGHT", "REGISTER"), b, (MC.reg - 40) * 100 / 40);
}
static void m_help(const char **l, int *n)
{
    static const char *const H0[] = {"#MOODS", "K1 song  K2 colour  K3 rhythm  K4 height", "SELECT key  ALGO voicing  PRESET length",
        "white 1-7: chord on that step  8: I high", "white 9-16: jump to chord 1-8", "black (hold): colour the chord: minor/major",
        " 7 maj7 open wait sparkly 6 dim aug power inv", "OCT-/+: bass style   REC: chords into STEPS",
        "#TRICKS", "FX surprise  SEL swap  ENV waiting", "LFO shadow  EDIT push  GLO lift (key up)", "ARP ripple  SEQ hold the chord"};
    static const char *const H1[] = {"#HARMONY", "K1 progression K2 extensions K3 rhythm K4 reg.", "SELECT key  ALGO voicing  PRESET harm. rhythm",
        "white 1-7: diatonic I..VII  8: I 8va", "white 9-16: progression chord 1-8", "black held: B1 maj/min B2 7 B3 maj7 B4 sus2",
        " B5 sus4 B6 add9 B7 6 B8 dim B9 aug B10 5 B11 inv", "OCT-/+: bass pattern   REC: capture to STEPS",
        "#TRICKS", "FX deceptive  SEL tritone/relative sub", "LFO modal interchange  EDIT V7/x  GLO modulate", "ENV 4-3 susp.  ARP arpeggio  SEQ fermata"};
    const char *const *h = S.nerd ? H1 : H0;
    for (int i = 0; i < 12; i++) l[i] = h[i];
    *n = 12;
}
static void m_leds(uint32_t *btn, uint32_t *keys)
{
    if (ci >= 0 && ci < 8) *keys |= BIT(WHITE_KEY[8 + ci]);
    for (int b = 0; b < NBLACK; b++) if (mods & BIT(b)) *keys |= BIT(BLACK_KEY[b]);
    (void)btn;
}
static int m_save(uint8_t *b, int max) { if (max < (int)sizeof MC) return 0; memcpy(b, &MC, sizeof MC); return (int)sizeof MC; }
static void m_load(const uint8_t *b, int n) { if (n == (int)sizeof MC) { memcpy(&MC, b, sizeof MC); MC.prog %= NPROG; MC.rhythm %= NRHY; } }
static void m_init(void) { H.scale = PROGS[MC.prog].scale; base_key = H.key; }

Engine E_MOODS = {"MOODS", "HARMONY", SRC_CHORDS, 0, MT, {{0}}, m_init, m_start, m_stop, m_pulse, 0, m_input, m_knobs, m_draw,
                  m_trick, 0, m_help, m_save, m_load, m_leds};

/* ================================================================== SONG ================================== */
enum { SEC_CALM, SEC_GROOVE, SEC_BUILD, SEC_DROP };
typedef struct { const char *name; uint8_t prog, rhythm, bass, voicing, colour, mel, brk; int8_t reg; } SongStyle;
static const SongStyle STY[] = {
    {"LIQUID DNB", 13, 10, 6, VOICE_DROP2, 2, 7, 8, 62},
    {"BOSSA", 21, 6, 3, VOICE_SHELL, 2, 0, 15, 60},
    {"TRANCE", 11, 9, 5, VOICE_OPEN, 1, 4, 13, 64},
    {"LOFI", 34, 0, 1, VOICE_DROP2, 3, 7, 15, 58},
    {"ANIME", 8, 7, 2, VOICE_CLOSE, 1, 6, 13, 64},
    {"GOSPEL", 35, 8, 4, VOICE_SPREAD, 2, 0, 15, 60},
    {"SYNTHWAVE", 33, 1, 2, VOICE_OPEN, 1, 4, 13, 62},
    {"DEEP HOUSE", 25, 2, 5, VOICE_CLOSE, 2, 8, 12, 60},
    {"JUNGLE", 12, 10, 6, VOICE_CLOSE, 1, 2, 9, 60},
};
#define NSTY COUNT(STY)
typedef struct { uint8_t style, sec, parts, build_bars, dens; } SongCfg;
static SongCfg SG = {0, SEC_GROOVE, 15, 8, 50};
static uint32_t build_from;
static int pend_sec = -1;
extern void breaks_set(int brk, int on);             /* breaks.c */

static const TrickDef ST[NTRICK] = {
    {"SURPRISE", "DECEPTIVE", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {100}, RGB(255, 120, 60)},
    {"SWAP", "SUBSTITUTE", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {100}, RGB(80, 180, 255)},
    {"SIGH", "APPOGGIATURA", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {70}, RGB(255, 200, 40)},
    {"SHADOW", "MODAL BORROW", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(100, 90, 200)},
    {"NEW IDEA", "NEW MOTIF", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(60, 210, 120)},
    {"LIFT", "MODULATE", TK_ONESHOT, {{"STEP", "SEMITONES"}, {0}, {0}, {0}}, {1}, {5}, {1}, RGB(60, 210, 120)},
    {"RIPPLE", "ARPEGGIO", TK_LATCH, {{"SPEED", "RATE"}, {"WAY", "ORDER"}, {"WIDTH", "OCTAVES"}, {"LENGTH", "GATE"}},
     {0, 0, 1, 10}, {3, 3, 3, 100}, {1, 0, 2, 60}, RGB(255, 150, 200)},
    {"HOLD", "FERMATA", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(0, 200, 230)},
};
extern void tunes_trick_from_song(int t, int ev);    /* melody.c: SIGH and NEW IDEA */

static void apply_style(void)
{
    const SongStyle *s = &STY[SG.style % NSTY];
    MC.prog = s->prog; MC.rhythm = s->rhythm; MC.bass = s->bass; MC.voicing = s->voicing; MC.colour = s->colour; MC.reg = s->reg;
    TC.style = s->mel;
    H.scale = PROGS[MC.prog].scale;
    ci = -1;
}
static int build_boost(uint32_t p)
{
    if (SG.sec != SEC_BUILD) return SG.sec == SEC_DROP ? 40 : 0;
    uint32_t len = (uint32_t)SG.build_bars * PBAR, d = p - build_from;
    return d >= len ? 100 : (int)(d * 100 / len);
}
static void song_pulse(uint32_t p)
{
    song_on = 1;
    if (pend_sec >= 0 && p % PBAR == 0) {
        SG.sec = (uint8_t)pend_sec;
        pend_sec = -1;
        build_from = p;
        if (SG.sec == SEC_DROP) {
            out_drum(DV_CRASH, 127, p, PPQN);
            out_drum(DV_KICK, 127, p, P16);
            out_cc(PART_CHORDS, 74, 127, p);
        }
        if (SG.sec == SEC_CALM) out_release_part(PART_BASS);
        breaks_set(STY[SG.style % NSTY].brk, (SG.parts & 8) && SG.sec != SEC_CALM);
    }
    int boost = build_boost(p);
    if (SG.sec == SEC_BUILD) {
        if (p % P16 == 0) out_cc(PART_CHORDS, 74, 40 + boost * 87 / 100, p);
        if (boost >= 100 && p % PBAR == 0) { pend_sec = SEC_DROP; }
        if (boost >= 100 && p % PBAR == PBAR - P16) pend_sec = SEC_DROP;
    }
    int calm = SG.sec == SEC_CALM;
    uint8_t keep_r = MC.rhythm;
    if (calm) MC.rhythm = 0;
    moods_gen(p, SG.parts & 1, (SG.parts & 4) && !calm, boost);
    MC.rhythm = keep_r;
    if (SG.parts & 2) {
        uint8_t d = TC.density;
        TC.density = (uint8_t)CLAMP((int)SG.dens * (calm ? 50 : 100) / 100 + boost / 3, 0, 100);
        tunes_gen(p, boost);
        TC.density = d;
    }
    if (SG.sec == SEC_BUILD && boost > 60 && p % P16 == 0 && (SG.parts & 8)) {   /* the snare roll of a build */
        int rate = boost > 90 ? 1 : boost > 75 ? 2 : 4;
        if ((p / P16) % (uint32_t)rate == 0) out_drum(DV_SNARE, 40 + boost / 2, p, P16 / 2);
    }
}
static void song_start(void) { song_on = 1; moods_reset(clock_gen()); tunes_reset(clock_gen()); breaks_set(STY[SG.style % NSTY].brk, (SG.parts & 8) && SG.sec != SEC_CALM); }
static void song_stop(void) { song_on = 0; ci = -1; }
static void song_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    int v;
    if (in->enc[E_SELECT]) { v = SG.style; enc_wrap(&v, in->enc[E_SELECT], NSTY); SG.style = (uint8_t)v; apply_style(); }
    if (in->enc[E_ALGO]) { v = H.key; enc_wrap(&v, in->enc[E_ALGO], 12); H.key = (uint8_t)v; base_key = v; rebuild = 1; }
    if (in->enc[E_PRESET]) { v = H.scale; enc_wrap(&v, in->enc[E_PRESET], NSCALES); H.scale = (uint8_t)v; }
    if (in->enc[E_K1]) { v = MC.prog; enc_wrap(&v, in->enc[E_K1], NPROG); MC.prog = (uint8_t)v; if (T.running) jump_to = 0; else ci = -1; }
    if (in->enc[E_K2]) { v = SG.dens; enc_add(&v, in->enc[E_K2] * 5, 0, 100); SG.dens = (uint8_t)v; }
    if (in->enc[E_K3]) { v = MC.rhythm; enc_wrap(&v, in->enc[E_K3], NRHY); MC.rhythm = (uint8_t)v; }
    if (in->enc[E_K4]) { v = SG.build_bars; enc_add(&v, in->enc[E_K4], 1, 32); SG.build_bars = (uint8_t)v; }
    if (pressed & BIT(B_REC)) capture_to_steps(-1, 0);
    uint32_t pass = 0;
    for (int k = 0; k < NKEYS; k++) {
        int w = white_index(k);
        if (w >= 0 && w < 4 && (kdown & BIT(k))) {
            if (T.running) pend_sec = w; else { SG.sec = (uint8_t)w; build_from = 0; }
            continue;
        }
        if (w >= 4 && w < 8 && (kdown & BIT(k))) {
            SG.parts ^= (uint8_t)BIT(w - 4);
            if (w == 4) out_release_part(PART_CHORDS);
            if (w == 6) out_release_part(PART_BASS);
            if (w == 7) breaks_set(STY[SG.style % NSTY].brk, (SG.parts & 8) && SG.sec != SEC_CALM);
            continue;
        }
        if (kdown & BIT(k)) pass |= BIT(k);
        if (kup & BIT(k)) pass |= BIT(k);
    }
    keys_harmony(kdown & pass, kup & pass);
    (void)released;
}
static void song_trick(int t, int ev)
{
    if (t == TR_ENV || t == TR_EDIT) { tunes_trick_from_song(t, ev); return; }
    m_trick(t, ev);
}
static void song_draw(void)
{
    char sub[24], kn[6];
    note_name(H.key, H.key, kn, 0);
    s4_fmt(sub, 24, "%s %s", kn, NN(SCALES[H.scale].normal, SCALES[H.scale].nerd));
    ui_header(STY[SG.style % NSTY].name, sub, TH->accent);
    static const char *const SEC[4][2] = {{"CALM", "BREAKDOWN"}, {"GROOVE", "GROOVE"}, {"BUILD", "BUILD-UP"}, {"DROP", "DROP"}};
    static const uint16_t SC[4] = {RGB(90, 170, 255), RGB(60, 200, 120), RGB(255, 160, 40), RGB(255, 60, 120)};
    for (int i = 0; i < 4; i++) {
        int x = 6 + i * 57, y = CY + 20;
        if (!gfx_rows(y - 3, 28)) break;
        int on = SG.sec == i, pend = pend_sec == i && (now_ms / 200) % 2;
        gfx_pill(x, y, 54, 22, on || pend ? SC[i] : mix565(SC[i], TH->glass, 150), on);
        gfx_text_out_c(x + 27, y + 7, SEC[i][S.nerd], 1, WHITE, darken(SC[i], 110));
    }
    if (SG.sec == SEC_BUILD && T.running) ui_meter(10, CY + 46, 220, 5, build_boost(clock_now()), SC[2]);
    moods_draw_chord(CY + 54, 0);
    static const char *const PN[4] = {"CHORDS", "MELODY", "BASS", "DRUMS"};
    for (int i = 0; i < 4; i++) {
        int x = 6 + i * 57, y = CY + 116;
        if (!gfx_rows(y - 3, 20)) break;
        int on = SG.parts & BIT(i);
        uint16_t c = theme_part_color(i == 0 ? PART_CHORDS : i == 1 ? PART_LEAD : i == 2 ? PART_BASS : PART_DRUMS);
        gfx_round(x, y, 54, 16, 8, on ? c : TH->cell, on ? 230 : 140);
        gfx_text_c(x + 27, y + 5, PN[i], 1, on ? WHITE : TH->dim);
    }
    draw_strip(CY + 140);
}
static void song_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    kb->color = TH->accent;
    ui_knob_val(kb, 0, NN("SONG", "CHANGES"), PROGS[MC.prog].normal, MC.prog * 100 / (NPROG - 1));
    ui_knob_int(kb, 1, NN("MELODY", "DENSITY"), SG.dens, 0, 100);
    ui_knob_val(kb, 2, "RHYTHM", NN(RHY[MC.rhythm].normal, RHY[MC.rhythm].nerd), MC.rhythm * 100 / (NRHY - 1));
    char b[12];
    s4_fmt(b, 12, "%d BARS", SG.build_bars);
    ui_knob_val(kb, 3, NN("BUILD", "BUILD LEN"), b, SG.build_bars * 100 / 32);
}
static void song_help(const char **l, int *n)
{
    static const char *const H0[] = {"#SONG", "white 1-4: CALM GROOVE BUILD DROP", "white 5-8: chords melody bass drums on/off",
        "white 9-16: jump to chord 1-8", "black (hold): chord colours", "K1 song K2 melody K3 rhythm K4 build bars",
        "SELECT style  ALGO key  PRESET mood", "REC: the last bars into STEPS", "#TRICKS", "FX surprise SEL swap ENV sigh LFO shadow",
        "EDIT new idea GLO lift ARP ripple SEQ hold"};
    static const char *const H1[] = {"#HARMONY+MELODY", "white 1-4: breakdown groove build-up drop", "white 5-8: harmony melody bass drums",
        "white 9-16: progression chord 1-8", "black held: chord extensions", "K1 progression K2 density K3 harm. rhythm K4 build",
        "SELECT style  ALGO key  PRESET mode", "REC: capture to STEPS", "#TRICKS", "FX deceptive SEL substitution ENV appoggiatura",
        "LFO borrow EDIT new motif GLO modulate ARP arp SEQ fermata"};
    const char *const *h = S.nerd ? H1 : H0;
    for (int i = 0; i < 11; i++) l[i] = h[i];
    *n = 11;
}
static void song_leds(uint32_t *btn, uint32_t *keys)
{
    *keys |= BIT(WHITE_KEY[SG.sec & 3]);
    for (int i = 0; i < 4; i++) if (SG.parts & BIT(i)) *keys |= BIT(WHITE_KEY[4 + i]);
    m_leds(btn, keys);
}
static int song_save(uint8_t *b, int max) { if (max < (int)sizeof SG) return 0; memcpy(b, &SG, sizeof SG); return (int)sizeof SG; }
static void song_load(const uint8_t *b, int n) { if (n == (int)sizeof SG) memcpy(&SG, b, sizeof SG); SG.style %= NSTY; SG.sec &= 3; }

Engine E_SONG = {"SONG", "HARMONY+MELODY", SRC_CHORDS, 0, ST, {{0}}, 0, song_start, song_stop, song_pulse, 0, song_input,
                 song_knobs, song_draw, song_trick, 0, song_help, song_save, song_load, song_leds};

#ifdef S4A_VIEW
#include "s4a_view.h"
static void fill_chord(S4AMoodsView *v)
{
    v->has_chord = 0;
    if (!H.has_chord && ci < 0) return;
    v->has_chord = 1;
    v->root = (uint8_t)((cur.root + 120) % 12);
    v->q = (uint8_t)cur.q;
    v->bass = (uint8_t)(cur.bass < 0 ? 255 : (cur.bass + 120) % 12);
    v->fn = cur.fn;
    s4_strncpy(v->roman, cur.roman, sizeof v->roman - 1);
    v->roman[sizeof v->roman - 1] = 0;
    chord_symbol(cur.root, cur.q, cur.bass, H.key, v->symbol);
    v->ntones = H.ntones;
    for (int i = 0; i < H.ntones && i < 8; i++) v->tones[i] = H.tones[i];
}
void moods_view(S4AMoodsView *v)
{
    memset(v, 0, sizeof *v);
    fill_chord(v);
    v->ci = (int8_t)ci;
    v->prog = MC.prog;
    v->nprog = (uint8_t)PROGS[MC.prog].n;
    for (int i = 0; i < PROGS[MC.prog].n && i < 16; i++) {
        v->step_root[i] = PROGS[MC.prog].c[i].root;
        v->step_q[i] = PROGS[MC.prog].c[i].q;
        v->step_beats[i] = PROGS[MC.prog].c[i].beats;
    }
    v->running = E_MOODS.running;
}
void song_view(S4ASongView *v)
{
    memset(v, 0, sizeof *v);
    const SongStyle *s = &STY[SG.style % NSTY];
    s4_strncpy(v->name, s->name, sizeof v->name - 1);
    v->style = SG.style; v->sec = SG.sec; v->parts = SG.parts; v->build_bars = SG.build_bars; v->dens = SG.dens;
    v->running = E_SONG.running;
    v->build = SG.sec == SEC_BUILD && T.running ? (uint16_t)(build_boost(clock_now()) * 10) : SG.sec == SEC_DROP ? 1000 : 0;
    s4_strncpy(v->prog, PROGS[MC.prog].normal, sizeof v->prog - 1);
}
#endif
