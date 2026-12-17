/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * DICE / ALEATORIC: six ways of making notes by chance, each a loop that can be locked, half-locked or left
 * to wander: TURING (a shift register, after Music Thinking Machines' Turing Machine), MARKOV (weighted steps),
 * PINK 1/f (Voss-McCartney), DRUNK (Brownian), RAIN (sparse, long notes) and CHORD DICE (functional moves). */
#include "s4a.h"
#include "ui.h"

enum { A_TURING, A_MARKOV, A_PINK, A_DRUNK, A_RAIN, A_CHORDS, NALG };
static const char *const ALG_N[NALG][2] = {{"MEMORY", "TURING"}, {"HABITS", "MARKOV"}, {"NATURE", "PINK 1/f"}, {"WANDER", "BROWNIAN"},
                                           {"RAIN", "SPARSE RAIN"}, {"CHORD DICE", "FUNCTIONAL DICE"}};
static const uint8_t ALG_FACE[NALG] = {FACE_COOL, FACE_HAPPY, FACE_ZEN, FACE_FLOATY, FACE_DREAMY, FACE_MAGIC};
static const uint16_t RATES[6] = {12, 16, 24, 32, 48, 96};
static const char *const RATE_NM[6] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4"};

typedef struct { int8_t deg; uint8_t vel, on, len; } DStep;
typedef struct { uint8_t algo, lock, dens, range, len, rate; uint16_t reg; DStep st[32]; DStep slot[16][32]; uint16_t slot_used; } DCfg;
static DCfg D = {A_TURING, 70, 60, 2, 16, 2, 0xB5A3};
static uint32_t next_at, cnt;
static int pos = -1, last_deg, pink[4], drift_off, chord_deg;
static uint32_t pos_ms;
static int rec_mod;
static Rng dr = {0xC0FFEEu};

static const TrickDef DT[NTRICK] = {
    {"REROLL", "REROLL", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(255, 120, 60)},
    {"FREEZE", "FREEZE", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(80, 180, 255)},
    {"LOOSE", "HUMANIZE", TK_LATCH, {{"TIME", "TIMING"}, {"STRENGTH", "VELOCITY"}, {0}, {0}}, {0, 0}, {12, 40}, {4, 20}, RGB(255, 200, 40)},
    {"DRIFT", "DRIFT", TK_LATCH, {{"HOW FAR", "RANGE"}, {0}, {0}, {0}}, {1}, {7}, {3}, RGB(170, 110, 255)},
    {"NUDGE ONE", "NUDGE ONE", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(60, 210, 120)},
    {"OCTAVES", "OCTAVE JUMP", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {30}, RGB(255, 90, 170)},
    {"ROLLS", "DICE ROLLS", TK_LATCH, {{"CHANCE", "PROB"}, {"ROLLS", "RATCHET"}, {0}, {0}}, {0, 2}, {100, 4}, {30, 3}, RGB(255, 150, 200)},
    {"TO STEPS", "CAPTURE", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(0, 200, 230)},
};
static int dt_on(int t) { return E_DICE.ts[t].on; }
static int dt_p(int t, int k) { return E_DICE.ts[t].p[k]; }

/* ------------------------------------------------------------------ the algorithms --- */
static int span(void) { return SCALES[H.scale].n * D.range; }
static DStep gen_step(int i)
{
    DStep s = {0, (uint8_t)(70 + rng_n(&dr, 45)), (uint8_t)((int)rng_n(&dr, 100) < D.dens), 1};
    int sp = span();
    switch (D.algo) {
    case A_TURING: {
        int bit = D.reg & 1;
        if ((int)rng_n(&dr, 100) >= D.lock) bit ^= 1;
        D.reg = (uint16_t)((D.reg >> 1) | (bit << 15));
        s.deg = (int8_t)((D.reg >> 8) * sp / 256);
        s.on = (uint8_t)(((D.reg >> 2) & 15) * 100 / 16 < D.dens);
        break;
    }
    case A_MARKOV: {
        int r = (int)rng_n(&dr, 100), d;
        if (r < 40) d = rng_n(&dr, 2) ? 1 : -1;
        else if (r < 60) d = rng_n(&dr, 2) ? 2 : -2;
        else if (r < 70) d = 0;
        else if (r < 90) { int home = (int)rng_n(&dr, 2) ? 0 : 4; d = home + SCALES[H.scale].n * (last_deg / SCALES[H.scale].n) - last_deg; }
        else d = (int)rng_n(&dr, 7) - 3;
        s.deg = (int8_t)CLAMP(last_deg + d, 0, sp - 1);
        break;
    }
    case A_PINK: {
        for (int k = 0; k < 4; k++) if ((i & ((1 << k) - 1)) == 0) pink[k] = (int)rng_n(&dr, (uint32_t)(sp / 4 + 1));
        s.deg = (int8_t)CLAMP(pink[0] + pink[1] + pink[2] + pink[3], 0, sp - 1);
        break;
    }
    case A_DRUNK: {
        int d = (int)rng_n(&dr, 3) - 1;
        if (rng_n(&dr, 8) == 0) d *= 2;
        int v = last_deg + d;
        if (v < 0) v = -v;
        if (v >= sp) v = 2 * (sp - 1) - v;
        s.deg = (int8_t)CLAMP(v, 0, sp - 1);
        break;
    }
    case A_RAIN:
        s.on = (uint8_t)((int)rng_n(&dr, 300) < D.dens);
        s.deg = (int8_t)rng_n(&dr, (uint32_t)sp);
        s.len = (uint8_t)(4 + rng_n(&dr, 12));
        s.vel = (uint8_t)(45 + rng_n(&dr, 40));
        break;
    default:                                         /* CHORD DICE: chord tones of the rolled chord */
        s.deg = (int8_t)(chord_deg + 2 * (int)rng_n(&dr, 4));
        break;
    }
    last_deg = s.deg;
    return s;
}
static void reroll_all(void) { for (int i = 0; i < 32; i++) D.st[i] = gen_step(i); }

/* the next chord by its function: home -> away -> tension -> home, with detours */
static int roll_chord(int deg)
{
    int r = (int)rng_n(&dr, 100);
    switch (deg) {
    case 0: return r < 40 ? 3 : r < 65 ? 4 : r < 85 ? 5 : 1;            /* I -> IV V vi ii */
    case 3: case 1: return r < 50 ? 4 : r < 75 ? 0 : 1;                 /* IV, ii -> V I ii */
    case 4: case 6: return r < 70 ? 0 : 5;                              /* V -> I, or the deceptive vi */
    case 5: return r < 50 ? 3 : r < 80 ? 1 : 4;
    default: return r < 50 ? 5 : 3;
    }
}

/* ------------------------------------------------------------------ playing --- */
static int deg_note(int deg)
{
    int base = 48 + (D.range <= 1 ? 12 : 0);
    int n = scale_degree_note(H.key, H.scale, deg + drift_off, base / 12);
    return CLAMP(n, 24, 108);
}
static void d_start(void) { next_at = clock_gen(); cnt = 0; pos = -1; }
static void d_pulse(uint32_t p)
{
    if ((int32_t)(p - next_at) < 0) return;
    int rp = RATES[D.rate % 6];
    next_at += (uint32_t)rp;
    int L = CLAMP(D.len, 2, 32), i = (int)(cnt % (uint32_t)L);
    if (i == 0 && cnt) {
        if (D.algo == A_CHORDS) {
            chord_deg = roll_chord(chord_deg);
            if (!E_MOODS.running && !E_SONG.running) {
                int q = diatonic_quality(H.key, H.scale, chord_deg, 1), t[8], n = chord_notes(H.key, q, t);
                H.root = (int8_t)(scale_degree_note(H.key, H.scale, chord_deg, 0) % 12);
                H.q = (uint8_t)q;
                H.has_chord = 1;
                n = chord_notes(H.root, q, t);
                H.ntones = (uint8_t)n;
                for (int k = 0; k < n; k++) H.tones[k] = (uint8_t)(t[k] % 12);
                int v[8], nv = voice_chord(H.root, q, -1, VOICE_CLOSE, 60, 0, 0, v);
                for (int k = 0; k < nv; k++) out_note(PART_DICE, v[k], 70, p, (uint32_t)rp * (uint32_t)L - 4);
            }
        }
        if (dt_on(TR_LFO)) drift_off = CLAMP(drift_off + (int)rng_n(&dr, 3) - 1, -dt_p(TR_LFO, 0), dt_p(TR_LFO, 0));
    }
    cnt++;
    int lock = dt_on(TR_SEL) ? 100 : D.lock;
    if (D.algo == A_TURING) {
        if (!dt_on(TR_SEL)) D.st[i] = gen_step(i);   /* the register itself is the loop */
    } else if ((int)rng_n(&dr, 100) >= lock) {
        D.st[i] = gen_step(i);
    }
    DStep s = D.st[i];
    pos = i;
    pos_ms = now_ms;
    if (!s.on) return;
    int n = deg_note(s.deg);
    if (dt_on(TR_GLO) && (int)rng_n(&dr, 100) < dt_p(TR_GLO, 0)) n += rng_n(&dr, 2) ? 12 : -12;
    int vel = s.vel;
    int32_t at = (int32_t)swing_at(p, T.swing);
    if (dt_on(TR_ENV)) {
        at += (int32_t)rng_n(&dr, (uint32_t)(2 * dt_p(TR_ENV, 0) + 1)) - dt_p(TR_ENV, 0);
        vel += (int)rng_n(&dr, (uint32_t)(2 * dt_p(TR_ENV, 1) + 1)) - dt_p(TR_ENV, 1);
    }
    if ((int32_t)(at - (int32_t)p) < 0) at = (int32_t)p;
    uint32_t len = (uint32_t)rp * s.len * 8u / 10u;
    int rolls = dt_on(TR_ARP) && (int)rng_n(&dr, 100) < dt_p(TR_ARP, 0) ? dt_p(TR_ARP, 1) : 1;
    for (int r = 0; r < rolls; r++)
        out_note(PART_DICE, CLAMP(n, 0, 127), CLAMP(vel - r * 8, 1, 127), (uint32_t)at + (uint32_t)(r * rp / rolls), rolls > 1 ? (uint32_t)rp / (uint32_t)rolls - 2 : len);
}

static void to_steps(void)
{
    CapEv ev[32];
    int L = CLAMP(D.len, 2, 32), n = 0, rp = RATES[D.rate % 6];
    for (int i = 0; i < L; i++)
        if (D.st[i].on) ev[n++] = (CapEv){(uint32_t)(i * rp), (uint32_t)rp * D.st[i].len * 8 / 10, PART_DICE,
                                          (uint8_t)deg_note(D.st[i].deg), D.st[i].vel, 0};
    int bars = (L * rp + PBAR - 1) / PBAR;
    int tr = seq_capture(ev, n, 0, bars <= 1 ? 1 : bars <= 2 ? 2 : 4, 0);
    char b[16];
    s4_fmt(b, 16, "TRACK %d", tr + 1);
    toast(NN("COPIED TO STEPS", "CAPTURED"), b);
}
static void d_trick(int t, int ev)
{
    if (ev != TEV_PRESS) return;
    if (t == TR_FX) { reroll_all(); D.reg = (uint16_t)rng_next(&dr); }
    if (t == TR_EDIT) { int i = (int)rng_n(&dr, (uint32_t)CLAMP(D.len, 2, 32)); D.st[i] = gen_step(i); D.st[i].on = 1; }
    if (t == TR_SEQ) to_steps();
    if (t == TR_LFO) drift_off = 0;
}
static void d_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    int v;
    rec_mod = (in->btn >> B_REC) & 1;
    if (in->enc[E_SELECT]) { v = D.algo; enc_wrap(&v, in->enc[E_SELECT], NALG); D.algo = (uint8_t)v; }
    if (in->enc[E_ALGO]) { v = H.scale; enc_wrap(&v, in->enc[E_ALGO], NSCALES); H.scale = (uint8_t)v; }
    if (in->enc[E_PRESET]) { v = D.rate; enc_add(&v, in->enc[E_PRESET], 0, 5); D.rate = (uint8_t)v; }
    if (in->enc[E_K1]) { v = D.lock; enc_add(&v, in->enc[E_K1] * 5, 0, 100); D.lock = (uint8_t)v; }
    if (in->enc[E_K2]) { v = D.dens; enc_add(&v, in->enc[E_K2] * 5, 0, 100); D.dens = (uint8_t)v; }
    if (in->enc[E_K3]) { v = D.range; enc_add(&v, in->enc[E_K3], 1, 4); D.range = (uint8_t)v; }
    if (in->enc[E_K4]) { v = D.len; enc_add(&v, in->enc[E_K4], 2, 32); D.len = (uint8_t)v; }
    for (int k = 0; k < NKEYS; k++) {
        int w = white_index(k);
        if (w < 0 || !(kdown & BIT(k))) continue;
        if (rec_mod) { memcpy(D.slot[w], D.st, sizeof D.st); D.slot_used |= (uint16_t)BIT(w); toast(NN("REMEMBERED", "STORED"), ""); }
        else if (D.slot_used & BIT(w)) memcpy(D.st, D.slot[w], sizeof D.st);
        else toast(NN("EMPTY: REC + KEY", "EMPTY SLOT"), NN("to remember", "REC + key stores"));
    }
    uint32_t blacks = 0;                             /* black keys: play along on the DICE part */
    for (int b = 0; b < NBLACK; b++) blacks |= BIT(BLACK_KEY[b]);
    app_keys_play(in, kdown & blacks, kup & blacks, PART_DICE, 12);
    (void)pressed; (void)released;
}

static void d_draw(void)
{
    char sub[24];
    s4_fmt(sub, 24, "%s " CH_DOT " %s", RATE_NM[D.rate % 6], NN(SCALES[H.scale].normal, SCALES[H.scale].nerd));
    ui_header(ALG_N[D.algo][S.nerd], sub, RGB(230, 180, 0));
    int cx = 120, cy = CY + 100, R = 72, L = CLAMP(D.len, 2, 32);
    if (gfx_rows(cy - R - 14, 2 * R + 28)) {
        gfx_ring(cx, cy, R, 2, TH->cell_line, 160);
        int sp = span();
        for (int i = 0; i < L; i++) {
            int ang = -90 + i * 360 / L;
            float rad = (float)ang * 0.0174533f;
            const DStep *s = &D.st[i];
            int rr = R - 2 - (s->on ? s->deg * 30 / MAX(1, sp) : 0);
            int x = cx + (int)(s4_cosf(rad) * (float)rr), y = cy + (int)(s4_sinf(rad) * (float)rr);
            int now = i == pos && T.running && now_ms - pos_ms < 500;
            if (s->on) {
                if (now) gfx_glow(x, y, 14, WHITE, 220);
                gfx_bubble(x, y, 4 + s->vel / 40, theme_track_color(s->deg % 8));
            } else {
                gfx_circle(x, y, 2, TH->dim, 150);
            }
            if (now) gfx_ring(x, y, 9, 2, TH->play, 255);
        }
        gfx_icon(cx, cy - 6, 16, ICON_DICE, WHITE);
        gfx_face(cx + 20, cy + 14, 10, ALG_FACE[D.algo]);
    }
    if (D.algo == A_TURING && gfx_rows(CB - 12, 10))
        for (int b = 0; b < 16; b++) gfx_circle(16 + b * 14, CB - 7, 4, (D.reg >> (15 - b)) & 1 ? TH->accent : TH->cell, 255);
    if (D.algo != A_TURING && gfx_rows(CB - 14, 12)) {
        char b[24];
        s4_fmt(b, 24, "%s %d%%", NN("KEEPS", "LOCK"), dt_on(TR_SEL) ? 100 : D.lock);
        gfx_text(10, CB - 11, b, 1, TH->text);
        for (int s = 0; s < 16; s++) gfx_circle(140 + s * 6, CB - 8, 2, D.slot_used & BIT(s) ? TH->accent : TH->cell, 255);
    }
}
static void d_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    kb->color = RGB(230, 180, 0);
    ui_knob_val(kb, 0, NN("KEEP", "LOCK"), D.lock >= 100 ? NN("LOCKED", "LOCKED") : D.lock <= 0 ? NN("WILD", "CHAOS") : "", D.lock);
    if (D.lock > 0 && D.lock < 100) s4_fmt(kb->value[0], 12, "%d%%", D.lock);
    ui_knob_int(kb, 1, NN("NOTES", "DENSITY"), D.dens, 0, 100);
    char b[12];
    s4_fmt(b, 12, "%d OCT", D.range);
    ui_knob_val(kb, 2, NN("WIDTH", "RANGE"), b, D.range * 25);
    ui_knob_int(kb, 3, NN("LOOP", "LENGTH"), D.len, 2, 32);
}
static void d_help(const char **l, int *n)
{
    static const char *const H0[] = {"#DICE", "SELECT: how the dice think", "K1 keep (wild..locked) K2 notes K3 width",
        "K4 loop length  ALGO mood  PRESET speed", "white keys: recall a loop", "REC + white key: remember this loop", "#TRICKS",
        "FX reroll SEL freeze ENV loose LFO drift", "EDIT nudge one GLO octaves ARP rolls", "SEQ copy the loop into STEPS"};
    static const char *const H1[] = {"#ALEATORIC", "SELECT: algorithm", "K1 lock K2 density K3 range K4 length", "ALGO scale  PRESET rate",
        "white keys: recall slot 1-16", "REC + white: store slot", "#TRICKS", "FX reroll SEL freeze ENV humanize LFO drift",
        "EDIT nudge one GLO octave jump ARP ratchet", "SEQ capture to STEPS"};
    const char *const *h = S.nerd ? H1 : H0;
    for (int i = 0; i < 10; i++) l[i] = h[i];
    *n = 10;
}
static void d_leds(uint32_t *btn, uint32_t *keys)
{
    for (int s = 0; s < 16; s++) if (D.slot_used & BIT(s)) *keys |= BIT(WHITE_KEY[s]);
    (void)btn;
}
static int d_save(uint8_t *b, int max) { if (max < (int)sizeof D) return 0; memcpy(b, &D, sizeof D); return (int)sizeof D; }
static void d_load(const uint8_t *b, int n) { if (n == (int)sizeof D) { memcpy(&D, b, sizeof D); D.algo %= NALG; } }
static void d_init(void) { reroll_all(); }

Engine E_DICE = {"DICE", "ALEATORIC", SRC_DICE, 0, DT, {{0}}, d_init, d_start, 0, d_pulse, 0, d_input, d_knobs, d_draw,
                 d_trick, 0, d_help, d_save, d_load, d_leds};

#ifdef S4A_VIEW
#include "s4a_view.h"
void dice_view(S4ADiceView *v)
{
    memset(v, 0, sizeof *v);
    v->algo = D.algo; v->lock = D.lock; v->dens = D.dens; v->range = D.range; v->len = D.len; v->rate = D.rate;
    v->n = D.len;
    for (int i = 0; i < D.len && i < 32; i++) {
        v->deg[i] = D.st[i].deg;
        v->on[i] = D.st[i].on;
        v->vel[i] = D.st[i].vel;
    }
    v->pos = (int8_t)pos;
    v->running = E_DICE.running;
}
#endif
