/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * TUNES / MELODY: a melody composer that follows the chords. It thinks in motifs (a rhythm cell + a contour)
 * and develops them over a phrase the way melodies are taught (repetition, sequence, inversion, question and
 * answer, a cadence home), with chord tones on the strong beats and gap-fill after leaps (Meyer, Narmour,
 * Huron: docs/RESEARCH.md section 3). Degrees are resolved against the harmony at the moment they play, so a
 * motif bends to every chord change. */
#include "s4a.h"
#include "ui.h"

TunesCfg TC = {0, 55, 35, 60, 1, 72};
typedef struct { const char *name, *nerd; uint8_t grid, leap, gate, chords_only, acc; int8_t dens; } MStyle;
static const MStyle MS[] = {
    {"SINGER", "CANTABILE", 2, 30, 90, 0, 0, 0},
    {"BLUES", "BLUES", 2, 40, 80, 0, 0, 0},
    {"JAZZ", "BEBOP", 2, 35, 70, 0, 0, 20},
    {"ACID", "ACID 303", 1, 60, 40, 0, 1, 30},
    {"TRANCE", "TRANCE ARP", 1, 50, 50, 1, 1, 40},
    {"CHORO", "CHORO", 1, 45, 70, 0, 0, 35},
    {"ANIME", "J-POP", 2, 55, 85, 0, 0, 10},
    {"LIQUID", "LIQUID", 4, 30, 100, 0, 0, -15},
    {"MINIMAL", "MINIMAL", 2, 10, 60, 0, 0, -35},
};
#define NMS COUNT(MS)

typedef struct { uint16_t t, len; int8_t deg; uint8_t vel, flags; } MNote;
#define MF_STRONG 1
#define MF_CAD 2
#define MF_HALF 4
static MNote mot[16], phr[128];
static int nmot, nphr, mot_bars_left;
static uint32_t ph_start;
static int ph_len;                   /* pulses */
static int last_note = -1, cur_note = -1;
static uint32_t cur_ms;
static int new_idea, held_center = -1, glide_on;
static Rng mr = {0x1234567u};
static int song_mode;

static const TrickDef TT[NTRICK] = {
    {"SIGH", "APPOGGIATURA", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {70}, RGB(255, 120, 60)},
    {"ECHO", "SEQUENCE", TK_LATCH, {{"STEPS", "INTERVAL"}, {0}, {0}, {0}}, {-4}, {4}, {1}, RGB(80, 180, 255)},
    {"GLIDE", "LEGATO", TK_LATCH, {{"OVERLAP", "OVERLAP"}, {0}, {0}, {0}}, {0}, {24}, {8}, RGB(255, 200, 40)},
    {"TRILL", "TRILL", TK_LATCH, {{"SPEED", "RATE"}, {"UP/DOWN", "NEIGHBOUR"}, {0}, {0}}, {1, 0}, {3, 1}, {2, 0}, RGB(170, 110, 255)},
    {"NEW IDEA", "NEW MOTIF", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(60, 210, 120)},
    {"FLIP", "INVERSION", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(255, 90, 170)},
    {"RUN", "FLOURISH", TK_LATCH, {{"NOTES", "NOTES"}, {"UP/DOWN", "DIRECTION"}, {0}, {0}}, {3, 0}, {8, 1}, {5, 0}, RGB(255, 150, 200)},
    {"HOLD", "LOOP PHRASE", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(0, 200, 230)},
};
static int tt_on(int t)
{
    if (song_mode) return t == TR_FX ? E_SONG.ts[TR_ENV].on : 0;     /* in SONG the SIGH lives on ENV */
    return E_TUNES.ts[t].on;
}
static int tt_p(int t, int k) { return song_mode && t == TR_FX ? E_SONG.ts[TR_ENV].p[0] : E_TUNES.ts[t].p[k]; }

/* ------------------------------------------------------------------ composing --- */
static void make_motif(void)
{
    const MStyle *st = &MS[TC.style % NMS];
    int dens = CLAMP(TC.density + st->dens, 5, 100), g = st->grid, deg = 0, prev_leap = 0;
    nmot = 0;
    for (int s = 0; s < 16 && nmot < 16; s += g) {
        int strong = s == 0 || s == 8, p = strong ? dens + 30 : (s % 4 == 0 ? dens : dens - 20);
        if (s == 0 && rng_n(&mr, 100) < 80) p = 100;
        if ((int)rng_n(&mr, 100) >= p) continue;
        int iv;
        if (prev_leap) iv = prev_leap > 0 ? -1 : 1;             /* gap-fill: step back after a leap */
        else if ((int)rng_n(&mr, 100) < TC.leaps * (st->leap) / 50) iv = (int)rng_n(&mr, 4) + 2;
        else iv = (int)rng_n(&mr, 3) - 1;
        if (iv > 1 && rng_n(&mr, 2)) iv = -iv;
        if (nmot == 0) iv = (int)rng_n(&mr, 3) - 1;
        if (deg + iv > 7 || deg + iv < -7) iv = -iv;
        prev_leap = (iv > 2 || iv < -2) ? iv : 0;
        deg += iv;
        mot[nmot++] = (MNote){(uint16_t)(s * P16), 0, (int8_t)deg, (uint8_t)(strong ? 105 : 85), (uint8_t)(strong ? MF_STRONG : 0)};
    }
    if (nmot < 2) {
        mot[0] = (MNote){0, 0, 0, 105, MF_STRONG};
        mot[1] = (MNote){8 * P16, 0, 2, 95, MF_STRONG};
        nmot = 2;
    }
    for (int i = 0; i < nmot; i++) {
        int end = i + 1 < nmot ? mot[i + 1].t : PBAR;
        mot[i].len = (uint16_t)MIN(end - mot[i].t, 8 * P16);
    }
}
static void add_bar(int bar, int shift, int invert, int cadence)
{
    for (int i = 0; i < nmot && nphr < 128; i++) {
        MNote n = mot[i];
        n.t = (uint16_t)(n.t + bar * PBAR);
        n.deg = (int8_t)((invert ? -n.deg : n.deg) + shift);
        if (cadence && i == nmot - 1) {
            n.len = (uint16_t)(PBAR - mot[i].t - 4);
            n.deg = cadence == 2 ? 4 : 0;
            n.flags |= cadence == 2 ? MF_HALF : MF_CAD;
        }
        phr[nphr++] = n;
    }
}
static void make_phrase(void)
{
    static const uint8_t BARS[3] = {2, 4, 8};
    int bars = BARS[TC.phrase % 3];
    if (new_idea || mot_bars_left <= 0 || (int)rng_n(&mr, 100) >= TC.repeat) {
        make_motif();
        mot_bars_left = 2;
        new_idea = 0;
    }
    mot_bars_left--;
    nphr = 0;
    int up = rng_n(&mr, 2) ? 1 : -1;
    for (int b = 0; b < bars; b++) {
        int role = b % 4, last = b == bars - 1, half = bars >= 4 && b == bars / 2 - 1;
        switch (role) {
        case 0: add_bar(b, 0, 0, last ? 1 : 0); break;
        case 1: add_bar(b, up, 0, last ? 1 : half ? 2 : 0); break;                   /* sequence */
        case 2: add_bar(b, 0, (int)rng_n(&mr, 100) < 50, last ? 1 : 0); break;        /* contrast */
        default: add_bar(b, 0, 0, last ? 1 : 2); break;                               /* answer: cadence */
        }
    }
    ph_len = bars * PBAR;
}

/* ------------------------------------------------------------------ resolving a degree to a note --- */
static int center_note(int boost)
{
    int c = held_center >= 0 ? held_center : TC.reg + boost / 8;
    return scale_snap(H.key, H.scale, c);
}
static int nearest_tone(int n, int root_only)
{
    if (!H.ntones) return n;
    int best = n, bd = 99;
    for (int d = -6; d <= 6; d++) {
        int pc = ((n + d) % 12 + 12) % 12, ok = 0;
        if (root_only) ok = pc == H.root;
        else for (int i = 0; i < H.ntones; i++) if (H.tones[i] == pc) ok = 1;
        int ad = d < 0 ? -d : d;
        if (ok && ad < bd) { bd = ad; best = n + d; }
    }
    return best;
}
static int resolve(const MNote *m, int boost, int deg_extra)
{
    const MStyle *st = &MS[TC.style % NMS];
    int deg = m->deg + deg_extra;
    if (tt_on(TR_GLO)) deg = -deg;
    int n = scale_step(H.key, H.scale, center_note(boost), deg);
    if (TC.style == 1 && !(m->flags & MF_STRONG)) n = scale_snap(H.key, SC_BLUES, n);
    if (st->chords_only || (m->flags & MF_STRONG)) n = nearest_tone(n, 0);
    if (m->flags & MF_CAD) n = nearest_tone(n, 1);
    return CLAMP(n, 24, 108);
}

/* ------------------------------------------------------------------ playing --- */
static void emit(int n, int vel, uint32_t at, uint32_t len)
{
    out_note(PART_LEAD, n, vel, at, len);
    last_note = cur_note;
    cur_note = n;
    cur_ms = now_ms;
}
static void play_note(const MNote *m, uint32_t at, int boost, int deg_extra)
{
    const MStyle *st = &MS[TC.style % NMS];
    int n = resolve(m, boost, deg_extra), vel = m->vel + boost / 5;
    uint32_t len = (uint32_t)m->len * st->gate / 100u;
    if (st->acc && rng_n(&mr, 4) == 0) vel += 20;
    if (tt_on(TR_ENV) || glide_on) len = m->len + (uint32_t)(song_mode ? 8 : tt_p(TR_ENV, 0));
    if (len < 6) len = 6;
    if (tt_on(TR_LFO) && m->len >= PPQN / 2) {       /* TRILL: alternate with the neighbour */
        static const uint8_t rate[4] = {P16, P16 / 2, P16 / 3, P16 / 4};
        int r = rate[tt_p(TR_LFO, 0) & 3], nb = scale_step(H.key, H.scale, n, tt_p(TR_LFO, 1) ? -1 : 1);
        for (uint32_t t = 0, k = 0; t + (uint32_t)r <= m->len; t += (uint32_t)r, k++) emit(k % 2 ? nb : n, vel - 10, at + t, (uint32_t)r - 2);
        return;
    }
    if ((m->flags & MF_STRONG) && m->len >= PPQN / 2 && tt_on(TR_FX) && (int)rng_n(&mr, 100) < tt_p(TR_FX, 0)) {
        int up = scale_step(H.key, H.scale, n, 1);   /* SIGH: lean on the note above, then resolve down */
        uint32_t h = m->len / 2;
        emit(up, vel + 8, at, h - 2);
        emit(n, vel - 12, at + h, MAX(6u, len - h));
        return;
    }
    emit(n, CLAMP(vel, 1, 127), at, len);
}
static void gen(uint32_t p, int boost)
{
    if (p % 4) return;                               /* the grid of a motif is 16ths; 4 pulses is fine enough */
    if (ph_len == 0 || (int32_t)(p - ph_start) < 0) { ph_start = p; make_phrase(); }
    uint32_t pt = p - ph_start;
    if (pt >= (uint32_t)ph_len) {
        ph_start += pt / (uint32_t)ph_len * (uint32_t)ph_len;
        pt %= (uint32_t)ph_len;
        if (!tt_on(TR_SEQ)) make_phrase();
    }
    int deg_extra = 0;
    uint32_t look = pt;
    if (tt_on(TR_SEL) && (pt / PBAR) % 2 == 1) { look = pt - PBAR; deg_extra = tt_p(TR_SEL, 0); }   /* ECHO */
    if (tt_on(TR_ARP) && pt % PBAR == PBAR - (uint32_t)tt_p(TR_ARP, 0) * (P16 / 2)) {               /* RUN into the next bar */
        int k = tt_p(TR_ARP, 0), dir = tt_p(TR_ARP, 1) ? -1 : 1;
        int target = scale_snap(H.key, H.scale, center_note(boost));
        for (int i = 0; i < k; i++)
            emit(scale_step(H.key, H.scale, target, -dir * (k - i)), 70 + i * 4, p + (uint32_t)i * (P16 / 2), P16 / 2 - 2);
    }
    for (int i = 0; i < nphr; i++)
        if (phr[i].t == look) play_note(&phr[i], p, boost, deg_extra);
}
void tunes_reset(uint32_t p) { ph_len = 0; ph_start = p; }
void tunes_gen(uint32_t p, int boost) { song_mode = 1; gen(p, boost); }
void tunes_trick_from_song(int t, int ev)
{
    if (t == TR_EDIT && ev == TEV_PRESS) { new_idea = 1; toast(NN("NEW IDEA", "NEW MOTIF"), ""); }
}

static void t_start(void) { song_mode = 0; tunes_reset(clock_gen()); }
static void t_stop(void) { if (glide_on) { out_cc(PART_LEAD, 65, 0, clock_gen()); glide_on = 0; } }
static void t_pulse(uint32_t p) { song_mode = 0; gen(p, 0); }

static void t_trick(int t, int ev)
{
    if (t == TR_EDIT && ev == TEV_PRESS) { new_idea = 1; if (!T.running) make_phrase(); }
    if (t == TR_ENV) {
        int on = E_TUNES.ts[TR_ENV].on;
        if (on != glide_on) {                         /* portamento on the synth while gliding */
            if (on) pf_midi(S.part[PART_LEAD].ports, (uint8_t)(0xB0 | S.part[PART_LEAD].ch), 65, 127);
            else pf_midi(S.part[PART_LEAD].ports, (uint8_t)(0xB0 | S.part[PART_LEAD].ch), 65, 0);
            glide_on = on;
        }
    }
}
static void t_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    int v;
    if (in->enc[E_SELECT]) { v = TC.style; enc_wrap(&v, in->enc[E_SELECT], NMS); TC.style = (uint8_t)v; new_idea = 1; }
    if (in->enc[E_ALGO]) { v = H.scale; enc_wrap(&v, in->enc[E_ALGO], NSCALES); H.scale = (uint8_t)v; if (!H.has_chord) harmony_default_chord(); }
    if (in->enc[E_PRESET]) { v = TC.phrase; enc_add(&v, in->enc[E_PRESET], 0, 2); TC.phrase = (uint8_t)v; }
    if (in->enc[E_K1]) { v = TC.density; enc_add(&v, in->enc[E_K1] * 5, 0, 100); TC.density = (uint8_t)v; }
    if (in->enc[E_K2]) { v = TC.reg; enc_add(&v, in->enc[E_K2], 48, 96); TC.reg = (int8_t)v; }
    if (in->enc[E_K3]) { v = TC.leaps; enc_add(&v, in->enc[E_K3] * 5, 0, 100); TC.leaps = (uint8_t)v; }
    if (in->enc[E_K4]) { v = TC.repeat; enc_add(&v, in->enc[E_K4] * 5, 0, 100); TC.repeat = (uint8_t)v; }
    if (pressed & BIT(B_REC)) capture_to_steps(SRC_MELODY, 0);
    app_keys_play(in, kdown, kup, PART_LEAD, 0);
    for (int k = NKEYS - 1; k >= 0; k--)             /* the highest held key steers the melody */
        if (in->keys & BIT(k)) { held_center = KEY_NOTE0 + k + 12; H.center = (int8_t)held_center; break; }
    if (!in->keys) { held_center = -1; H.center = -1; }
    (void)released;
}

static void t_draw(void)
{
    char sub[24], kn[6];
    note_name(H.key, H.key, kn, 0);
    s4_fmt(sub, 24, "%s %s", kn, NN(SCALES[H.scale].normal, SCALES[H.scale].nerd));
    ui_header(NN(MS[TC.style % NMS].name, MS[TC.style % NMS].nerd), sub, RGB(255, 90, 170));
    int y0 = CY + 20, h = 112;
    if (gfx_rows(y0, h + 2)) {
        ui_panel(6, y0, 228, h);
        if (!nphr && !ph_len) make_phrase();          /* nothing yet: a phrase to look at (the generator re-anchors it) */
        int lo = 127, hi = 0, ns[128], L = ph_len ? ph_len : 1, np = ph_len ? nphr : 0;   /* just after a reset: empty */
        for (int i = 0; i < np; i++) { ns[i] = resolve(&phr[i], 0, 0); lo = MIN(lo, ns[i]); hi = MAX(hi, ns[i]); }
        if (lo > hi) { lo = 60; hi = 72; }
        lo -= 2; hi += 2;
        int span = MAX(12, hi - lo);
        uint32_t pt = T.running && ph_len ? (clock_now() - ph_start) % (uint32_t)ph_len : 0;
        int bars = ph_len / PBAR;
        for (int b = 1; b < bars; b++) gfx_fill_a(10 + b * 220 / bars, y0 + 6, 1, h - 12, TH->cell_line, 160);
        for (int i = 0; i < np; i++) {
            int x = 10 + (int)phr[i].t * 220 / L, w = MAX(4, (int)phr[i].len * 220 / L - 1);
            int y = y0 + h - 8 - (ns[i] - lo) * (h - 16) / span;
            int strong = phr[i].flags & (MF_STRONG | MF_CAD | MF_HALF);
            uint16_t c = phr[i].flags & MF_CAD ? FN_COLOR[FN_T] : phr[i].flags & MF_HALF ? FN_COLOR[FN_D] : strong ? TH->accent : TH->accent2;
            int playing = T.running && pt >= phr[i].t && pt < (uint32_t)(phr[i].t + phr[i].len);
            gfx_round_grad(x, y - 3, w, 7, 3, lighten(c, 90), c, 255);
            if (playing) gfx_glow(x + 3, y, 9, WHITE, 200);
        }
        if (T.running) gfx_fill_a(10 + (int)pt * 220 / MAX(1, ph_len), y0 + 4, 2, h - 8, TH->play, 220);
    }
    int y = y0 + h + 6;
    if (gfx_rows(y, 40)) {
        char b[12] = "-";
        if (cur_note >= 0) note_name(cur_note, H.key, b, 1);
        int fresh = T.running && now_ms - cur_ms < 300;
        gfx_bubble(28, y + 18, fresh ? 18 : 15, RGB(255, 90, 170));
        gfx_text_out_c(28, y + 12, b, gfx_text_fit(b, 2, 30), WHITE, RGB(120, 20, 70));
        static const char *const PL[3] = {"2 BARS", "4 BARS", "8 BARS"};
        char info[40];
        s4_fmt(info, 40, "%s %s", NN("PHRASE", "PERIOD"), PL[TC.phrase % 3]);
        gfx_text(54, y + 4, info, 1, TH->text);
        if (H.has_chord) {
            char cs[16];
            chord_symbol(H.root, H.q, -1, H.key, cs);
            s4_fmt(info, 40, "%s %s", NN("FOLLOWING", "OVER"), cs);
        } else {
            s4_fmt(info, 40, "%s", NN("no chords: home chord", "no harmony: tonic"));
        }
        gfx_text(54, y + 16, info, 1, TH->dim);
        if (held_center >= 0) gfx_text(54, y + 28, NN("steered by your key", "centre: held key"), 1, TH->accent);
    }
}
static void t_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    char b[12];
    kb->color = RGB(255, 90, 170);
    ui_knob_int(kb, 0, NN("NOTES", "DENSITY"), TC.density, 0, 100);
    note_name(TC.reg, -1, b, 1);
    ui_knob_val(kb, 1, NN("HEIGHT", "REGISTER"), b, (TC.reg - 48) * 100 / 48);
    ui_knob_int(kb, 2, NN("JUMPS", "LEAPS"), TC.leaps, 0, 100);
    ui_knob_val(kb, 3, NN("REPEAT", "REPETITION"), TC.repeat > 66 ? NN("SAME", "HIGH") : TC.repeat > 33 ? NN("SOME", "MID") : NN("NEW", "LOW"), TC.repeat);
}
static void t_help(const char **l, int *n)
{
    static const char *const H0[] = {"#TUNES", "K1 notes  K2 height  K3 jumps  K4 repeat", "SELECT style  ALGO mood  PRESET phrase",
        "keys: play along; a held key steers it", "REC: the last bars into STEPS", "#TRICKS", "FX sigh  SEL echo  ENV glide  LFO trill",
        "EDIT new idea  GLO flip  ARP run  SEQ hold"};
    static const char *const H1[] = {"#MELODY", "K1 density K2 register K3 leaps K4 repetition", "SELECT style  ALGO scale  PRESET period",
        "keys: live; held key = melodic centre", "REC: capture to STEPS", "#TRICKS", "FX appoggiatura SEL sequence ENV legato",
        "LFO trill EDIT new motif GLO inversion", "ARP flourish  SEQ loop the phrase"};
    const char *const *h = S.nerd ? H1 : H0;
    int c = S.nerd ? 9 : 8;
    for (int i = 0; i < c; i++) l[i] = h[i];
    *n = c;
}
static int t_save(uint8_t *b, int max) { if (max < (int)sizeof TC) return 0; memcpy(b, &TC, sizeof TC); return (int)sizeof TC; }
static void t_load(const uint8_t *b, int n) { if (n == (int)sizeof TC) { memcpy(&TC, b, sizeof TC); TC.style %= NMS; } }

Engine E_TUNES = {"TUNES", "MELODY", SRC_MELODY, 0, TT, {{0}}, 0, t_start, t_stop, t_pulse, 0, t_input, t_knobs, t_draw,
                  t_trick, 0, t_help, t_save, t_load, 0};

#ifdef S4A_VIEW
#include "s4a_view.h"
void tunes_view(S4ATunesView *v)
{
    memset(v, 0, sizeof *v);
    for (int i = 0; i < nphr && i < 128; i++) {
        v->phr[i].at = (int16_t)phr[i].t;
        v->phr[i].len = (int16_t)phr[i].len;
        v->phr[i].deg = phr[i].deg;
        v->phr[i].vel = phr[i].vel;
        v->phr[i].flags = phr[i].flags;
    }
    v->n = nphr;
    v->style = TC.style; v->density = TC.density; v->leaps = TC.leaps; v->repeat = TC.repeat; v->phrase = TC.phrase;
    v->reg = TC.reg;
    v->running = E_TUNES.running;
    v->cur_note = (int8_t)cur_note;
    v->len = (uint16_t)MIN(ph_len, 65535);
    v->play = (uint16_t)MIN(T.running && ph_len > 0 ? clock_now() - ph_start : 0, 65535);
}
#endif
