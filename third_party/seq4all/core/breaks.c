/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * DRUMMER / BREAKBEAT: the classic breaks as MIDI drum parts (approximate transcriptions, credited to their
 * drummers and records) plus drum & bass and breakbeat templates, with a live chopper in the spirit of jungle
 * producers re-sequencing the Amen. No samples: the notes go to your drum machine through the drum map. */
#include "s4a.h"
#include "ui.h"

typedef struct { const char *name, *credit; uint16_t bpm; uint8_t bars; const char *k, *s, *h, *r, *t, *p; } Break;
#define B4(a, b, c, d) a b c d
static const Break BRK[] = {
    {"AMEN", "G.C. COLEMAN, THE WINSTONS 1969", 136, 4,
     B4("x.x.......xx....", "x.x.......xx....", "x.x.......x.....", "..x.......x....."),
     B4("....X..g.g..X..g", "....X..g.g..X..g", "....X..g.g....g.", ".g..X..g.g....g."), 0,
     B4("x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x.", "x.x.x.x.x.x.x.x.", "x.x.x.x.x.C.x.x."), 0, 0},
    {"THINK", "LYN COLLINS RECORD 1972", 110, 2, "x.....x...x..x..x.....x...x.....", "....X..g.g..X.......X..g.g..X.gX",
     "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.o.", 0, 0, 0},
    {"FUNKY DRUMMER", "CLYDE STUBBLEFIELD 1970", 100, 2, "x.x.......x..x..x.x.......x..x..", "....X..g.g.gX..g....X..g.g.gX..g",
     "xxxxxxxoxxxxxxxxxxxxxxxoxxxxxxxx", 0, 0, 0},
    {"APACHE", "INCREDIBLE BONGO BAND 1973", 118, 2, "x.....x...x.....x.....x.x.x.....", "....X.......X.......X.......X...",
     "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", 0, 0, "x..y..x.x..y..x.x..y..x.x..y..x."},
    {"IMPEACH", "THE HONEY DRIPPERS 1973", 96, 2, "x.......x.x.....x.......x.x...x.", "....X.......X.......X.......X...",
     "x.x.x.x.x.x.x.xox.x.x.x.x.x.x.x.", 0, 0, 0},
    {"TWO-STEP", "DRUM & BASS", 174, 2, "x.........x.....x.........x..x..", "....X.......X.......X..g....X...",
     "..x...x...x...x...x...x...x...x.", 0, 0, 0},
    {"HALFTIME", "DNB HALFTIME", 170, 1, "x......x..x.....", "........X.......", "x.x.x.x.x.x.x.x.", 0, 0, 0},
    {"JUMP UP", "DRUM & BASS", 174, 2, "x.........x.x...x.........x.....", "....X.......X.......X..g....X..g",
     "..x...x...x...x...x...x...x...x.", 0, 0, 0},
    {"LIQUID ROLLER", "DRUM & BASS", 174, 2, "x.........x.....x.......x.x.....", "....X..g....X.......X......gX..g",
     "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", 0, 0, 0},
    {"RAGGA JUNGLE", "JUNGLE", 165, 2, "x.x.......x.x...x.x.......x.....", "....X..g.g..X..g.g..X..g.g....X.",
     0, "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", 0, "...r......r.......r......r......"},
    {"STEPPA", "DRUM & BASS", 172, 1, "x.....x...x.....", "....X.......X...", "..x...x...x...x.", 0, 0, "r...r...r...r..."},
    {"BREAKSTEP", "BREAKSTEP", 140, 1, "x.......x.....x.", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, 0},
    {"UK GARAGE", "2-STEP GARAGE", 132, 2, "x......x..x.....x.....x...x.....", "....X.......X.......X.......X...",
     "..x...x...x...x...x...x...x...x.", 0, 0, "xyxyxyxyxyxyxyxyxyxyxyxyxyxyxyxy"},
    {"BIG BEAT", "BIG BEAT", 130, 1, "x.x...x.x.x.....", "....X.......X...", "x.x.x.x.x.x.x.x.", 0, 0, "....c.......c..."},
    {"NU SKOOL", "NU SKOOL BREAKS", 135, 1, "x.....x...x...x.", "....X.......X...", "x.xxx.x.x.xxx.x.", 0, 0, 0},
    {"BOOM BAP", "HIP HOP", 90, 2, "x......x..x.....x.......xx......", "....X.......X.......X.......X...",
     "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", 0, 0, 0},
    {"FOOTWORK", "CHICAGO FOOTWORK", 160, 1, "x..x..x...x..x..", "........X.......", "..x..x..x..x..x.", 0, 0, "....c.......c..c"},
    {"TAMBORZ" CH_ATIL_UP "O", "FUNK CARIOCA", 130, 1, "x..x......x..x..", "....c.......c...", 0, 0, "l..h..l.h..l..h.", 0},
};
#define NBRK COUNT(BRK)

typedef struct { uint8_t brk, chop, ghosts, feel, loop; } KCfg;
static KCfg K = {0, 0, 30, 30, 2};
static uint32_t cnt, next_at, chop_seed = 7;
static int cur16 = -1, stut_slice = -1, slam, fill_bar = -1;
static uint32_t cur_ms;

static const TrickDef KT[NTRICK] = {
    {"ROLL", "SNARE ROLL", TK_LATCH, {{"BUILD", "ACCEL."}, {0}, {0}, {0}}, {0}, {1}, {1}, RGB(255, 120, 60)},
    {"REVERSE", "REVERSE", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(80, 180, 255)},
    {"GHOSTS", "GHOST FLURRY", TK_LATCH, {{"CHANCE", "PROB"}, {0}, {0}, {0}}, {0}, {100}, {70}, RGB(255, 200, 40)},
    {"HALF-TIME", "HALF-TIME", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(170, 110, 255)},
    {"RE-CHOP", "RE-CHOP", TK_ONESHOT, {{"AMOUNT", "AMOUNT"}, {0}, {0}, {0}}, {0}, {100}, {50}, RGB(60, 210, 120)},
    {"DROP", "DROP", TK_LATCH, {{0}}, {0}, {0}, {0}, RGB(255, 90, 170)},
    {"STUTTER", "SLICE REPEAT", TK_LATCH, {{"SIZE", "SUBDIV"}, {0}, {0}, {0}}, {0}, {2}, {0}, RGB(255, 150, 200)},
    {"FILL", "FILL", TK_ONESHOT, {{0}}, {0}, {0}, {0}, RGB(0, 200, 230)},
};
static int kt_on(int t) { return E_BREAKS.ts[t].on; }
static int kt_p(int t, int k) { return E_BREAKS.ts[t].p[k]; }

static uint32_t h3(uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 13;
    return h;
}
static int loop16(void)
{
    static const uint8_t L[3] = {1, 2, 4};
    return MIN(BRK[K.brk].bars, L[K.loop % 3]) * 16;
}
static int slice16(void) { return loop16() / 16; }   /* the loop cut in 16: 16ths, 8ths or quarters */
static char lane(const char *l, int s)               /* step s of a lane, any s (the lane repeats) */
{
    int len = l ? (int)s4_strlen(l) : 0;
    if (len <= 0) return '.';
    s %= len;
    return l[s < 0 ? s + len : s];
}

/* ------------------------------------------------------------------ playing --- */
static void hit(int v, int vel, uint32_t at)
{
    if (v == DV_KICK && kt_on(TR_GLO)) return;
    out_drum(v, CLAMP(vel, 1, 127), at, P16 / 2);
}
static void play16(uint32_t p, int s, int bar)
{
    const Break *b = &BRK[K.brk];
    int n = loop16(), sl = slice16(), src = s;
    if (stut_slice >= 0 && kt_on(TR_ARP)) {          /* repeat the slice (or a half, a quarter of it) */
        int len = MAX(1, sl >> CLAMP(kt_p(TR_ARP, 0), 0, 2));
        src = stut_slice * sl + s % len;
    } else if (K.chop && (int)(h3((uint32_t)bar, (uint32_t)(s / sl), chop_seed) % 100) < K.chop) {
        src = (int)(h3((uint32_t)bar, (uint32_t)(s / sl), chop_seed ^ 77) % 16u) * sl + s % sl;
    }
    src = (src % n + n) % n;                         /* (a slice taken from a longer loop, before LOOP or the break changed) */
    if (kt_on(TR_SEL)) src = n - 1 - src;
    cur16 = src;
    cur_ms = now_ms;
    int feel = K.feel;
    uint32_t at = swing_at(p, MAX(T.swing, 50 + feel / 6));
    int hum = feel / 8;
    #define HV(v) ((v) + (hum ? (int)(h3(p, (uint32_t)(v), 3) % (uint32_t)(2 * hum + 1)) - hum : 0))
    char c = lane(b->k, src);
    if (c != '.') hit(DV_KICK, HV(c == 'X' ? 125 : 110), at);
    c = lane(b->s, src);
    int roll = kt_on(TR_FX);
    uint32_t lazy = at + (uint32_t)(feel / 12);
    if (!roll) {
        if (c == 'X' || c == 'x') hit(DV_SNARE, HV(c == 'X' ? 120 : 100), lazy);
        else if (c == 'g') hit(DV_GHOST, HV(60 + K.ghosts / 3), lazy);
        else if (c == 'c') hit(DV_CLAP, HV(110), at);
        else {
            int gp = kt_on(TR_ENV) ? kt_p(TR_ENV, 0) : K.ghosts * 35 / 100;
            if ((int)(h3((uint32_t)bar, (uint32_t)s, 99) % 100) < gp) hit(DV_GHOST, 55, lazy);
        }
    } else {                                         /* an accelerating roll across the bar */
        int pos = s % 16, rate = pos < 6 ? 4 : pos < 12 ? 2 : 1;
        if (pos % rate == 0) {
            hit(DV_SNARE, 60 + pos * 4, at);
            if (pos >= 12) hit(DV_SNARE, 70 + pos * 4, at + P16 / 2);
        }
    }
    c = lane(b->h, src);
    if (c == 'x') hit(DV_CH, HV(src % 2 ? 70 : 92), at);
    else if (c == 'o') hit(DV_OH, HV(95), at);
    c = lane(b->r, src);
    if (c == 'x') hit(DV_RIDE, HV(src % 2 ? 72 : 90), at);
    else if (c == 'C') hit(DV_CRASH, 115, at);
    c = lane(b->t, src);
    if (c == 'l') hit(DV_TOMLO, HV(105), at);
    else if (c == 'm') hit(DV_TOMMID, HV(105), at);
    else if (c == 'h') hit(DV_TOMHI, HV(100), at);
    c = lane(b->p, src);
    if (c == 'x') hit(DV_PERC1, HV(90), at);
    else if (c == 'y') hit(DV_PERC2, HV(80), at);
    else if (c == 'c') hit(DV_CLAP, HV(110), at);
    else if (c == 'r') hit(DV_RIM, HV(95), at);
}
static void k_start(void) { next_at = (clock_gen() + P16 - 1) / P16 * P16; cnt = 0; cur16 = -1; stut_slice = -1; }
static void k_pulse(uint32_t p)
{
    if ((int32_t)(p - next_at) < 0) return;
    next_at += P16;
    uint32_t c = cnt++;
    int bar = (int)(p / PBAR);
    if (slam && p % PBAR < P16) { out_drum(DV_CRASH, 125, p, PPQN); out_drum(DV_KICK, 127, p, P16); slam = 0; }
    if (fill_bar == bar && p % PBAR >= 2 * PPQN) {   /* a fill over beats 3 and 4 */
        static const uint8_t F[8] = {DV_SNARE, DV_SNARE, DV_TOMHI, DV_TOMHI, DV_TOMMID, DV_TOMMID, DV_TOMLO, DV_TOMLO};
        int k = (int)((p % PBAR - 2 * PPQN) / P16);
        out_drum(F[k / 1 % 8], 90 + k * 2, p, P16 / 2);
        if (k % 2 == 0) out_drum(DV_KICK, 100, p, P16 / 2);
        if (k == 7) { slam = 1; fill_bar = -1; }
        return;
    }
    if (kt_on(TR_LFO)) { if (c % 2) return; c /= 2; }
    play16(p, (int)(c % (uint32_t)loop16()), bar);
}
void breaks_set(int brk, int on)
{
    K.brk = (uint8_t)(brk % NBRK);
    engine_set_running(M_BREAKS, on);
}

static void k_trick(int t, int ev)
{
    if (t == TR_EDIT && ev == TEV_PRESS) { chop_seed = rnd(); if (K.chop < 10) K.chop = (uint8_t)kt_p(TR_EDIT, 0); }
    if (t == TR_ARP && E_BREAKS.ts[TR_ARP].on && ev == TEV_PRESS) stut_slice = cur16 >= 0 ? MIN(cur16 / slice16(), 15) : 0;
    if (t == TR_GLO && (ev == TEV_TAP || ev == TEV_RELEASE) && !E_BREAKS.ts[TR_GLO].on) slam = 1;
    if (t == TR_SEQ && ev == TEV_PRESS) {
        uint32_t g = clock_gen();
        fill_bar = (int)(g / PBAR) + (g % PBAR >= 2 * PPQN ? 1 : 0);
    }
}
static void k_input(const Input *in, uint32_t pressed, uint32_t released, uint32_t kdown, uint32_t kup)
{
    int v;
    if (in->enc[E_SELECT] || in->enc[E_K1]) { v = K.brk; enc_wrap(&v, in->enc[E_SELECT] + in->enc[E_K1], NBRK); K.brk = (uint8_t)v; }
    if (in->enc[E_ALGO]) { v = K.loop; enc_add(&v, in->enc[E_ALGO], 0, 2); K.loop = (uint8_t)v; }
    if (in->enc[E_PRESET]) { v = S.drum_map; enc_wrap(&v, in->enc[E_PRESET], NDMAP); S.drum_map = (uint8_t)v; settings_touch(); }
    if (in->enc[E_K2]) { v = K.chop; enc_add(&v, in->enc[E_K2] * 5, 0, 100); K.chop = (uint8_t)v; }
    if (in->enc[E_K3]) { v = K.ghosts; enc_add(&v, in->enc[E_K3] * 5, 0, 100); K.ghosts = (uint8_t)v; }
    if (in->enc[E_K4]) { v = K.feel; enc_add(&v, in->enc[E_K4] * 5, 0, 100); K.feel = (uint8_t)v; }
    if (pressed & BIT(B_REC)) capture_to_steps(SRC_BREAKS, 1);
    static const uint8_t BV[NBLACK] = {DV_KICK, DV_SNARE, DV_GHOST, DV_CH, DV_OH, DV_RIDE, DV_CRASH, DV_TOMLO, DV_TOMHI, DV_CLAP, DV_PERC1};
    for (int k = 0; k < NKEYS; k++) {
        if (!(kdown & BIT(k))) continue;
        int w = white_index(k), b = black_index(k);
        if (b >= 0) out_live_drum(BV[b], in->vel[k] ? in->vel[k] : 100);
        if (w >= 0) {
            int s = w * slice16();                   /* jump: the slice starts on the next 16th */
            if (T.running) { uint32_t g = clock_gen(); next_at = (g / P16 + 1) * P16; cnt = (uint32_t)s; }
            else {
                const Break *br = &BRK[K.brk];
                if (lane(br->k, s) != '.') out_live_drum(DV_KICK, 110);
                if (lane(br->s, s) != '.') out_live_drum(lane(br->s, s) == 'g' ? DV_GHOST : DV_SNARE, 105);
                if (lane(br->h, s) != '.') out_live_drum(DV_CH, 90);
                if (lane(br->r, s) != '.') out_live_drum(DV_RIDE, 90);
            }
        }
    }
    (void)released; (void)kup;
}

static void k_draw(void)
{
    const Break *b = &BRK[K.brk];
    char sub[24];
    s4_fmt(sub, 24, "%d BPM", b->bpm);
    ui_header(b->name, sub, RGB(255, 110, 70));
    if (gfx_rows(CY + 18, 12)) gfx_text(8, CY + 19, b->credit, 1, TH->dim);
    int n = loop16(), sl = slice16(), live = cur16 >= 0 && T.running && E_BREAKS.running && now_ms - cur_ms < 400;
    int y0 = CY + 34, cs = live ? cur16 / sl : -1;
    /* the 16 slices = the 16 white keys, counted 1-2-3-4 in groups like beats */
    for (int i = 0; i < 16; i++) {
        if (!gfx_rows(y0 - 2, 20)) break;
        int x = 6 + i * 14 + (i / 4) * 0, on = cs == i;
        uint16_t c = on ? RGB(255, 110, 70) : (i / 4) % 2 ? TH->accent3 : TH->accent2;
        gfx_pill(x, y0, 12, 16, c, on);
        char t[2] = {(char)('1' + i % 4), 0};
        gfx_text_c(x + 6, y0 + 5, t, 1, WHITE);
    }
    /* the lanes of the bar being played */
    static const char *const LN[6][2] = {{"KICK", "BD"}, {"SNARE", "SD"}, {"HATS", "HH"}, {"RIDE", "CY"}, {"TOMS", "TT"}, {"PERC", "PC"}};
    const char *lanes[6] = {b->k, b->s, b->h, b->r, b->t, b->p};
    int nl = 0;
    for (int l = 0; l < 6; l++) nl += lanes[l] != 0;
    int bar = cur16 >= 0 ? cur16 / 16 : 0, ly = y0 + 24, lh = MIN(28, (CB - 18 - ly) / MAX(1, nl)), row = 0;
    for (int l = 0; l < 6; l++) {
        if (!lanes[l]) continue;
        int y = ly + row * lh, cyl = y + lh / 2;
        row++;
        if (!gfx_rows(y, lh)) continue;
        uint16_t c = theme_track_color(l);
        gfx_text(6, cyl - 4, LN[l][S.nerd], 1, TH->text);
        for (int s = 0; s < 16; s++) {
            int x = 44 + s * 12, idx = bar * 16 + s;
            char ch = lane(lanes[l], idx);
            if (s % 4 == 0) gfx_fill_a(x, y + 2, 1, lh - 4, TH->cell_line, 120);
            if (live && cur16 == idx) gfx_round(x + 1, y + 2, 10, lh - 4, 3, TH->play, 90);
            if (ch == '.') { gfx_circle(x + 6, cyl, 1, TH->dim, 120); continue; }
            int r = ch == 'g' || ch == 'y' ? 3 : (ch == 'X' || ch == 'C') ? 5 : 4;
            gfx_bubble(x + 6, cyl, r, ch == 'g' ? mix565(c, WHITE, 120) : c);
        }
    }
    /* which bar of the loop, and the slice size */
    if (gfx_rows(CB - 16, 14)) {
        int bars = n / 16;
        char t[24];
        s4_fmt(t, 24, NN("PAD = %s", "SLICE %s"), sl == 1 ? "1/16" : sl == 2 ? "1/8" : "1/4");
        gfx_text(8, CB - 13, t, 1, TH->dim);
        if (bars > 1) ui_dots(120, CB - 10, bars, bar % bars, RGB(255, 110, 70));
        if (K.chop) { s4_fmt(t, 24, NN("CHOP %d", "RESEQ %d%%"), K.chop); gfx_text_r(232, CB - 13, t, 1, TH->dim); }
    }
}
static void k_knobs(KnobBar *kb)
{
    if (app_trick_held() >= 0) return;
    kb->color = RGB(255, 110, 70);
    ui_knob_val(kb, 0, NN("BREAK", "BREAK"), BRK[K.brk].name, K.brk * 100 / (NBRK - 1));
    ui_knob_int(kb, 1, NN("CHOP", "RE-SEQ"), K.chop, 0, 100);
    ui_knob_int(kb, 2, NN("GHOSTS", "GHOSTS"), K.ghosts, 0, 100);
    ui_knob_int(kb, 3, NN("FEEL", "LAYBACK"), K.feel, 0, 100);
}
static void k_help(const char **l, int *n)
{
    static const char *const H0[] = {"#DRUMMER", "K1 break K2 chop K3 ghosts K4 feel", "SELECT break  ALGO loop  PRESET drum notes",
        "white keys: jump to slice 1-16 of the loop", "black keys: kick snare ghost hat open ride", " crash tom tom clap perc", "REC: the last bars into STEPS",
        "#TRICKS", "FX roll SEL reverse ENV ghosts LFO half-time", "EDIT re-chop GLO drop ARP stutter SEQ fill"};
    static const char *const H1[] = {"#BREAKBEAT", "K1 break K2 re-sequence K3 ghosts K4 feel", "SELECT break  ALGO loop length  PRESET map",
        "white: 16 slices of the loop (16th/8th/4th)", "black: BD SD ghost CH OH ride crash LT HT CP perc", "transcriptions are approximate",
        "REC: capture to STEPS", "#TRICKS", "FX snare roll SEL reverse ENV ghost flurry", "LFO half-time EDIT re-chop GLO drop ARP stutter SEQ fill"};
    const char *const *h = S.nerd ? H1 : H0;
    for (int i = 0; i < 10; i++) l[i] = h[i];
    *n = 10;
}
static void k_leds(uint32_t *btn, uint32_t *keys)
{
    if (cur16 >= 0 && T.running && E_BREAKS.running) *keys |= BIT(WHITE_KEY[(cur16 / slice16()) % 16]);
    (void)btn;
}
static int k_save(uint8_t *b, int max) { if (max < (int)sizeof K) return 0; memcpy(b, &K, sizeof K); return (int)sizeof K; }
static void k_load(const uint8_t *b, int n) { if (n == (int)sizeof K) { memcpy(&K, b, sizeof K); K.brk %= NBRK; } }

Engine E_BREAKS = {"DRUMMER", "BREAKBEAT", SRC_BREAKS, 0, KT, {{0}}, 0, k_start, 0, k_pulse, 0, k_input, k_knobs, k_draw,
                   k_trick, 0, k_help, k_save, k_load, k_leds};

#ifdef S4A_VIEW
#include "s4a_view.h"
static uint8_t pat_hit(const char *pat, int i)
{
    char c;
    if (!pat) return 0;
    c = pat[i];
    return c == 'x' || c == 'X' || c == 'c' ? (uint8_t)(c == 'X' ? 2 : 1) : 0;
}
static uint8_t pat_ghost(const char *pat, int i) { return pat && pat[i] == 'g' ? 1 : 0; }
void breaks_view(S4ABreaksView *v)
{
    const Break *b = &BRK[K.brk % NBRK];
    memset(v, 0, sizeof *v);
    s4_strncpy(v->name, b->name, sizeof v->name - 1);
    s4_strncpy(v->credit, b->credit, sizeof v->credit - 1);
    v->brk = K.brk; v->chop = K.chop; v->ghosts = K.ghosts; v->feel = K.feel; v->loop = K.loop;
    v->bars = b->bars; v->slices = (uint8_t)(loop16() / 16);
    v->running = E_BREAKS.running;
    v->cur16 = (int8_t)cur16;
    v->n16 = (uint8_t)loop16();
    for (int i = 0; i < v->n16 && i < 64; i++) {
        v->hits[0][i] = pat_hit(b->k, i);
        v->hits[1][i] = pat_hit(b->s, i);
        v->hits[2][i] = pat_ghost(b->s, i);
        v->hits[3][i] = (uint8_t)(pat_hit(b->h, i) ? pat_hit(b->h, i) : pat_ghost(b->h, i) ? 2 : 0);
        v->hits[4][i] = pat_hit(b->r, i);
        v->hits[5][i] = (uint8_t)(pat_hit(b->t, i) ? pat_hit(b->t, i) : pat_hit(b->p, i) ? pat_hit(b->p, i) : pat_ghost(b->t, i) ? 2 : 0);
    }
}
#endif
