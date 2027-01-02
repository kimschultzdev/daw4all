/* daw4all -- Copyright (C) 2026 Kim Schultz (@kimschultz.jpg, kimschultz.com.br)
 * SPDX-License-Identifier: GPL-3.0-or-later -- see LICENSE */
/* gen_core.c -- seq4all's engines living inside daw4all (the seq4all side).
 *
 * This file takes the place of seq4all's FM-1 shell (app.c): it starts the engines, runs the
 * ones daw4all's GEN channels ask for, feeds them knob turns and tricks, and its pf_midi hands
 * every note the engines play to daw4all (gen.c) instead of a MIDI port. It includes only
 * seq4all's headers; gen.c includes only daw4all's, so the two never see each other's names.
 * The engines run on daw4all's AUDIO thread, pulse by pulse, driven by the song playhead. */
#include "s4a.h"
#include "gen_core.h"
#include "gfx.h"
#include "ui.h"
#include "s4a_view.h"
#include <string.h>

static void plain(char *s);

uint32_t now_ms, frame_no;
int cur_mode = M_HUB;
Engine *ENG[NMODES] = { &E_STEPS, &E_BUBBLES, &E_MOODS, &E_TUNES, &E_SONG, &E_DICE, &E_BREAKS, 0 };
uint16_t s4a_band[240 * S4A_BAND_H];

extern int s4a_fire_part, s4a_fire_src;
void clock_follow_start(uint32_t p);
void clock_follow(uint32_t p);

static gc_note_fn g_note;
static char g_toast[2][48];
static uint32_t g_toast_seq;
static int g_quiet;                       /* an edit is running: its preview notes stay out of the song */

/* GATE: how long a note is held, in % of what the engine wrote (10 staccato .. 200 overlapping). The
 * core has one gate per part, which engines share, so each engine puts its own in before it plays. */
enum { GATE_MIN = 10, GATE_MAX = 200, GATE_DEF = 90 };
static uint8_t g_gate[NMODES][2];

/* ---- what the core asks of a platform ---------------------------------------------------- */
uint32_t pf_ms(void) { return now_ms; }
void pf_midi(uint32_t ports, uint8_t st, uint8_t d1, uint8_t d2) {
    (void)ports;
    int type = st & 0xF0;
    if (!g_note || (type != 0x90 && type != 0x80)) return;
    if (g_quiet && type == 0x90 && d2) return;
    g_note(s4a_fire_src, s4a_fire_part, d1, type == 0x90 ? d2 : 0);
}
void pf_blit(int y, int h, const uint16_t *px) { (void)y; (void)h; (void)px; }
void pf_leds(uint32_t b, uint32_t k) { (void)b; (void)k; }
int pf_store_save(int obj, const void *p, int n) { (void)obj; (void)p; (void)n; return 0; }
int pf_store_load(int obj, void *p, int max) { (void)obj; (void)p; (void)max; return -1; }
uint32_t pf_lock(void) { return 0; }
void pf_unlock(uint32_t f) { (void)f; }
void pf_backlight(int l) { (void)l; }
int pf_ble_on(void) { return 0; }
void pf_ble_enable(int on) { (void)on; }
int pf_ble_connected(void) { return 0; }
int pf_bledev_state(void) { return 0; }
void pf_bledev_scan(int on) { (void)on; }
int pf_bledev_found(int i, char name[24]) { (void)i; (void)name; return 0; }
void pf_bledev_connect(int i) { (void)i; }
void pf_bledev_disconnect(void) {}
int pf_usb_host_state(void) { return 0; }
void pf_usb_host(int on) { (void)on; }
const char *pf_usb_host_name(void) { return ""; }
int pf_battery(void) { return -1; }

/* ---- what the engines ask of the shell (seq4all's app.c did these) ----------------------- */
void toast(const char *a, const char *b) {
    s4_strncpy(g_toast[0], a ? a : "", sizeof g_toast[0] - 1);
    s4_strncpy(g_toast[1], b ? b : "", sizeof g_toast[1] - 1);
    g_toast_seq++;
}
static void gate_use(int m);
static const char *mode_name(int m) { return m >= 0 && m < NMODES && ENG[m] ? (S.nerd ? ENG[m]->nerd : ENG[m]->normal) : "--"; }
const char *app_mode_name(int m) { return mode_name(m % NMODES); }
int app_launch_pulses(void) { return 0; }   /* daw4all starts engines at once; the song grid does the rest */
int app_engine_visible(const Engine *e) { (void)e; return 0; }
int app_trick_held(void) { return -1; }
int trick_active(const Engine *e, int t) { return e->ts[t].on; }
int trick_p(const Engine *e, int t, int k) { return e->ts[t].p[k]; }
void engine_set_running(int m, int on) {
    if (m < 0 || m >= NMODES || !ENG[m]) return;
    Engine *e = ENG[m];
    if (on && !e->running) { e->running = 1; if (T.running && e->start) e->start(); }
    if (!on && e->running) { e->running = 0; if (e->stop) e->stop(); }
}
void app_pulse(uint32_t p) {
    for (int m = 0; m < NMODES; m++) {
        Engine *e = ENG[m];
        if (e && e->running && e->pulse) { out_src = e->src; gate_use(m); e->pulse(p); }
    }
}
void app_transport(int running) {
    for (int m = 0; m < NMODES; m++) {
        Engine *e = ENG[m];
        if (!e || !e->running) continue;
        if (running && e->start) e->start();
        if (!running && e->stop) e->stop();
    }
}
void app_keys_play(const Input *in, uint32_t kdown, uint32_t kup, int part, int transpose) {
    (void)in; (void)kdown; (void)kup; (void)part; (void)transpose;   /* daw4all plays its own pads */
}
void capture_to_steps(int src, int drums) { (void)src; (void)drums; toast("PRINT", "use PRINT in daw4all's GEN tab"); }

/* knob bar helpers (the FM-1 drew them; daw4all draws its own) */
void ui_knob_val(KnobBar *kb, int i, const char *label, const char *val, int pct) {
    if (i < 0 || i > 3) return;
    kb->label[i] = label;
    s4_strncpy(kb->value[i], val, sizeof kb->value[i] - 1);
    kb->pct[i] = (uint8_t)CLAMP(pct, 0, 100);
}
void ui_knob_int(KnobBar *kb, int i, const char *label, int v, int lo, int hi) {
    char b[12];
    s4_fmt(b, sizeof b, "%d", v);
    ui_knob_val(kb, i, label, b, hi > lo ? (v - lo) * 100 / (hi - lo) : 0);
}
uint16_t ui_ink(void) { return 0xFFFF; }
uint16_t ui_ink_dim(void) { return 0x8410; }
void ui_panel_tint(int x, int y, int w, int h, uint16_t t, int a) { (void)x; (void)y; (void)w; (void)h; (void)t; (void)a; }
void ui_panel(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
int ui_chip_w(const char *s) { return (int)strlen(s) * 6 + 10; }
int ui_chip(int x, int y, const char *s, uint16_t c, int lit) { (void)x; (void)y; (void)s; (void)c; (void)lit; return 0; }
void ui_row(int y, int h, const char *label, const char *val, int sel, uint16_t c) { (void)y; (void)h; (void)label; (void)val; (void)sel; (void)c; }
void ui_meter(int x, int y, int w, int h, int pct, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)pct; (void)c; }
void ui_header(const char *title, const char *sub, uint16_t c) { (void)title; (void)sub; (void)c; }
void ui_dots(int cx, int y, int n, int cur, uint16_t c) { (void)cx; (void)y; (void)n; (void)cur; (void)c; }

/* ---- daw4all's side of the API ------------------------------------------------------------- */
void gc_init(gc_note_fn fn) {
    g_note = fn;
    font_init();
    settings_defaults();
    S.nerd = 1;                           /* the engines' technical names */
    S.clock_src = CLK_INTERNAL;           /* daw4all is the clock */
    S.clock_out = CLKOUT_OFF;
    S.transport_out = 0;
    S.thru = 0;
    S.stop_others = 0;
    for (int p = 0; p < NPARTS; p++) { S.part[p].ports = PORT_USB; S.part[p].mute = 0; S.part[p].prog = 128; }
    memset(g_gate, GATE_DEF, sizeof g_gate);
    clock_init();
    harmony_default_chord();
    for (int m = 0; m < NMODES; m++) {
        Engine *e = ENG[m];
        if (!e) continue;
        for (int t = 0; t < NTRICK; t++) for (int k = 0; k < 4; k++) e->ts[t].p[k] = e->tricks[t].def[k];
        if (e->init) e->init();
    }
}

int gc_modes(void) { return M_SETTINGS; }   /* STEPS .. DRUMMER */
int gc_mode_selectable(int m) { return m >= 0 && m < M_SETTINGS && m != M_SONG && ENG[m] != 0; }
const char *gc_mode_name(int m) { return mode_name(m); }
int gc_mode_src(int m) { return m >= 0 && m < NMODES && ENG[m] ? ENG[m]->src : -1; }
int gc_mode_takes(int m, int src) {          /* does a channel following mode m take a note from engine src? */
    if (m < 0 || m >= NMODES || !ENG[m]) return 0;
    if (m == M_SONG) return src == SRC_CHORDS || src == SRC_MELODY;   /* SONG = MOODS + TUNES together */
    return ENG[m]->src == src;
}
int gc_parts(void) { return NPARTS; }
int gc_part_drums(void) { return PART_DRUMS; }
const char *gc_part_name(int p) { return p >= 0 && p < NPARTS ? PART_NAME[p] : "ALL"; }
int gc_running(int m) { return m >= 0 && m < NMODES && ENG[m] && ENG[m]->running; }
void gc_run(int m, int on) {
    if (m == M_SONG && on) { engine_set_running(M_MOODS, 0); engine_set_running(M_TUNES, 0); }
    if ((m == M_MOODS || m == M_TUNES) && on && ENG[M_SONG]->running) return;   /* SONG already plays them */
    engine_set_running(m, on);
}

void gc_set_key(int key, int minor) {
    int sc = minor ? SC_AEOLIAN : SC_IONIAN;
    if (H.key == key % 12 && H.scale == sc) return;
    H.key = (uint8_t)(key % 12);
    H.scale = (uint8_t)sc;
    harmony_default_chord();
}
void gc_set_bpm(double bpm) { clock_set_bpm10((int)(bpm * 10 + 0.5)); }

void gc_start(uint32_t p) { clock_follow_start(p); }
void gc_stop(void) { clock_stop(); }
int  gc_playing(void) { return T.running; }
void gc_pulse(uint32_t p) { clock_follow(p); }
void gc_bg(uint32_t ms) {
    now_ms = ms;
    for (int m = 0; m < NMODES; m++) if (ENG[m] && ENG[m]->running && ENG[m]->bg) { gate_use(m); ENG[m]->bg(now_ms); }
}
void gc_panic(void) { panic(); }

void gc_knobs(int m, char label[4][16], char value[4][16], int pct[4]) {
    KnobBar kb;
    memset(&kb, 0, sizeof kb);
    if (m >= 0 && m < NMODES && ENG[m] && ENG[m]->knobs) ENG[m]->knobs(&kb);
    for (int i = 0; i < 4; i++) {
        s4_strncpy(label[i], kb.label[i] ? kb.label[i] : "--", 15);
        s4_strncpy(value[i], kb.value[i], 15);
        pct[i] = kb.pct[i];
    }
    if (m == M_STEPS && !strcmp(label[1], "EUCLID K")) {
        s4_strncpy(label[1], "HITS", 15);
        s4_strncpy(label[2], "ROTATION", 15);
    }
    if (m == M_MOODS) {                   /* the progression by its degrees, not by its nickname */
        s4_strncpy(label[0], "PROGRESSION", 15);
        s4_strncpy(value[0], PROGS[MC.prog].nerd, 15);
        s4_strncpy(label[1], "EXTENSIONS", 15);
    }
    for (int i = 0; i < 4; i++) {
        label[i][15] = value[i][15] = 0;
        plain(label[i]); plain(value[i]);
        if (!value[i][0]) s4_fmt(value[i], 16, "%d%%", pct[i]);
    }
}
/* knob 0..3 = K1..K4, 4 = SELECT, 5 = ALGO, 6 = PRESET (the FM-1's seven encoders) */
void gc_turn(int m, int knob, int delta) {
    static const int ENC[7] = { E_K1, E_K2, E_K3, E_K4, E_SELECT, E_ALGO, E_PRESET };
    if (m < 0 || m >= NMODES || !ENG[m] || !ENG[m]->input || knob < 0 || knob > 6) return;
    Input in;
    memset(&in, 0, sizeof in);
    in.enc[ENC[knob]] = (int16_t)delta;
    in.master = 4095;
    g_quiet = 1;
    ENG[m]->input(&in, 0, 0, 0, 0);
    g_quiet = 0;
}
void gc_page(int m, int dir) {   /* the FM-1's OCT- / OCT+ buttons: pages in most engines */
    if (m < 0 || m >= NMODES || !ENG[m] || !ENG[m]->input) return;
    Input in;
    memset(&in, 0, sizeof in);
    in.master = 4095;
    uint32_t b = BIT(dir < 0 ? B_OCTDN : B_OCTUP);
    in.btn = b;
    ENG[m]->input(&in, b, 0, 0, 0);
    in.btn = 0;
    ENG[m]->input(&in, 0, b, 0, 0);
}
const char *gc_trick_name(int m, int t) {
    if (m < 0 || m >= NMODES || !ENG[m] || !ENG[m]->tricks || t < 0 || t >= NTRICK) return "--";
    if (m == M_BUBBLES && t == TR_SEL) return "NEXT PARTICLE";
    if (m == M_DICE && t == TR_ARP) return "RATCHET";
    return ENG[m]->tricks[t].nerd;
}
int gc_trick_on(int m, int t) { return m >= 0 && m < NMODES && ENG[m] && t >= 0 && t < NTRICK ? ENG[m]->ts[t].on : 0; }
int gc_trick(int m, int t) {
    if (m < 0 || m >= NMODES || !ENG[m] || !ENG[m]->tricks || t < 0 || t >= NTRICK) return 0;
    Engine *e = ENG[m];
    if (e->tricks[t].kind == TK_ONESHOT) {
        if (e->trick) { e->trick(t, TEV_PRESS); e->trick(t, TEV_RELEASE); }
        return 2;
    }
    e->ts[t].on ^= 1;
    if (e->trick) e->trick(t, e->ts[t].on ? TEV_PRESS : TEV_RELEASE);
    return e->ts[t].on;
}
uint32_t gc_toast(const char **a, const char **b) { *a = g_toast[0]; *b = g_toast[1]; return g_toast_seq; }

/* the engines' patterns and settings, saved with the daw4all song */
int gc_save(uint8_t *b, int max) {
    int n = 8;
    if (max < 64) return 0;
    for (int m = 0; m < NMODES; m++) {
        Engine *e = ENG[m];
        int len = e && e->save ? e->save(b + n + 3, max - n - 3 - 4 - 8 * NTRICK) : 0;
        if (len < 0) len = 0;
        b[n] = (uint8_t)m; b[n + 1] = (uint8_t)(len & 255); b[n + 2] = (uint8_t)(len >> 8);
        n += 3 + len;
    }
    for (int m = 0; m < NMODES && n + 4 * NTRICK + 1 < max; m++) {   /* trick switches + their 4 values */
        if (!ENG[m]) continue;
        b[n++] = (uint8_t)(0x80 | m);
        for (int t = 0; t < NTRICK; t++) { b[n++] = ENG[m]->ts[t].on; for (int k = 0; k < 3; k++) b[n++] = (uint8_t)ENG[m]->ts[t].p[k]; }
    }
    int same = 1;                                                   /* gates: 0x7F, how many, values. Up to 1.3 a chunk of an unknown engine is skipped */
    for (unsigned i = 0; i < sizeof g_gate; i++) same &= ((uint8_t *)g_gate)[i] == GATE_DEF;
    if (!same && n + 3 + (int)sizeof g_gate < max) { b[n] = 0x7F; b[n + 1] = sizeof g_gate; b[n + 2] = 0; memcpy(b + n + 3, g_gate, sizeof g_gate); n += 3 + (int)sizeof g_gate; }
    memcpy(b, "S4AD", 4);
    uint32_t total = (uint32_t)n;
    memcpy(b + 4, &total, 4);
    return n;
}
void gc_load(const uint8_t *b, int len) {
    uint32_t total;
    if (len < 8 || memcmp(b, "S4AD", 4)) return;
    memcpy(&total, b + 4, 4);
    if ((int)total > len) return;
    memset(g_gate, GATE_DEF, sizeof g_gate);
    int n = 8;
    while (n + 3 <= (int)total) {
        int m = b[n];
        if (m & 0x80) {
            m &= 0x7F;
            if (n + 1 + 4 * NTRICK > (int)total || m >= NMODES || !ENG[m]) break;
            n++;
            for (int t = 0; t < NTRICK; t++) { ENG[m]->ts[t].on = b[n++] & 1; for (int k = 0; k < 3; k++) ENG[m]->ts[t].p[k] = (int8_t)b[n++]; }
            continue;
        }
        int l = b[n + 1] | (b[n + 2] << 8);
        n += 3;
        if (n + l > (int)total) break;
        if (m == 0x7F) for (int i = 0; i < l && i < (int)sizeof g_gate; i++) ((uint8_t *)g_gate)[i] = (uint8_t)CLAMP(b[n + i], GATE_MIN, GATE_MAX);
        if (m < NMODES && ENG[m] && ENG[m]->load) ENG[m]->load(b + n, l);
        n += l;
    }
}

/* ---- the picture of an engine: a snapshot, its settings, the step cursor ----------------------- */
/* seq4all's font has its own codes for flat, sharp, dim and half-dim: plain letters, never longer
 * than the buffer they came in (a name that grows past it is cut) */
static void plain_n(char *s, int max) {
    char o[48];
    int n = 0;
    for (const char *p = s; *p && n < (int)sizeof o - 5; p++) {
        const char *w = 0;
        if (*p == CH_FLAT[0]) w = "b";
        else if (*p == CH_SHARP[0]) w = "#";
        else if (*p == CH_DEG[0]) w = "dim";
        else if (*p == CH_HALFDIM[0]) w = "m7b5";
        if (w) while (*w) o[n++] = *w++;
        else if ((unsigned char)*p >= 32 && (unsigned char)*p < 127) o[n++] = *p;
    }
    if (n > max - 1) n = max - 1;
    o[n] = 0;
    memcpy(s, o, (size_t)n + 1);
}
static void plain(char *s) { plain_n(s, 16); }
static void put(char *to, int max, const char *from) { s4_strncpy(to, from, max - 1); to[max - 1] = 0; plain_n(to, max); }

static const char *const PHYSICS_N[] = { "CLOSED BOX", "PEG GRID", "CENTRAL PULL", "CROSSWIND", "ZERO GRAVITY", "FREE FALL" };
static const char *const PARTICLE_N[] = { "BUOYANT", "STANDARD", "DECAYING", "PERCUSSIVE", "ORBITAL", "REPLICATING" };
static const char *const OCTAVE_N[] = { "1 OCT", "2 OCT", "3 OCT", "4 OCT" };
static const char *const VOICING_N[] = { "CLOSE", "OPEN", "DROP 2", "SPREAD", "SHELL", "QUARTAL", "POWER" };
static const char *const CHORDLEN_N[] = { "1/2 BAR", "1 BAR", "2 BARS" };
static const char *const BASS_N[] = { "OFF", "ROOTS", "OCTAVES", "ROOT-FIFTH", "WALKING", "OFFBEAT", "SUSTAINED" };
static const char *const STYLE_N[] = { "CANTABILE", "BLUES", "BEBOP", "ACID 303", "ARPEGGIO", "CHORO", "J-POP", "LEGATO", "MINIMAL" };
static const char *const PHRASE_N[] = { "2 BARS", "4 BARS", "8 BARS" };
static const char *const ALGO_N[] = { "SHIFT REGISTER", "MARKOV CHAIN", "PINK NOISE 1/F", "RANDOM WALK", "SPARSE RANDOM", "CHORD TONES" };
static const char *const STEPRATE_N[] = { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
static const char *const LOOPLEN_N[] = { "1 BAR", "2 BARS", "3 BARS", "4 BARS" };
static const char *const FUNCTION_N[] = { "TONIC", "TONIC RELATIVE", "SUBDOMINANT", "SUBDOM. RELATIVE", "DOMINANT", "SECONDARY DOM.",
                                          "TRITONE SUB", "MODAL INTERCHANGE", "PASSING DIM.", "CHROMATIC" };

/* a setting without a knob: the FM-1 encoder that turns it (gc_turn's numbers), or its OCT buttons */
enum { BY_SELECT = 4, BY_ALGO, BY_PRESET, BY_OCT, BY_GATE, BY_GATE2 };
typedef struct { const char *label; int by, n; const char *const *name; } Setting;
#define NAMES(a) COUNT(a), a
static int gate_part(int m, int k) { return m == M_BUBBLES ? PART_BUBBLES : m == M_MOODS ? k ? PART_BASS : PART_CHORDS : m == M_TUNES ? PART_LEAD : PART_DICE; }
static void gate_use(int m) {
    for (int p = 0; p < NPARTS; p++) S.part[p].gate = GATE_DEF;
    if (m == M_BUBBLES || m == M_MOODS || m == M_TUNES || m == M_DICE) for (int k = 0; k < (m == M_MOODS ? 2 : 1); k++) S.part[gate_part(m, k)].gate = g_gate[m][k];
}
static const Setting SETTING[NMODES][GEN_SETS] = {
    [M_BUBBLES] = { { "PHYSICS", BY_ALGO, NAMES(PHYSICS_N) }, { "PARTICLE", BY_SELECT, NAMES(PARTICLE_N) }, { "RANGE", BY_PRESET, NAMES(OCTAVE_N) }, { "GATE", BY_GATE, 0, 0 } },
    [M_MOODS] = { { "VOICING", BY_ALGO, NAMES(VOICING_N) }, { "CHORD LENGTH", BY_PRESET, NAMES(CHORDLEN_N) }, { "BASS PATTERN", BY_OCT, NAMES(BASS_N) }, { "CHORD GATE", BY_GATE, 0, 0 }, { "BASS GATE", BY_GATE2, 0, 0 } },
    [M_TUNES] = { { "STYLE", BY_SELECT, NAMES(STYLE_N) }, { "PHRASE LENGTH", BY_PRESET, NAMES(PHRASE_N) }, { "GATE", BY_GATE, 0, 0 } },
    [M_DICE] = { { "ALGORITHM", BY_SELECT, NAMES(ALGO_N) }, { "STEP RATE", BY_PRESET, NAMES(STEPRATE_N) }, { "GATE", BY_GATE, 0, 0 } },
    [M_BREAKS] = { { "LOOP LENGTH", BY_ALGO, NAMES(LOOPLEN_N) } },
};
void gc_set_turn(int m, int i, int dir) {
    if (m < 0 || m >= NMODES || i < 0 || i >= GEN_SETS || !SETTING[m][i].label) return;
    if (SETTING[m][i].by >= BY_GATE) { uint8_t *g = &g_gate[m][SETTING[m][i].by - BY_GATE]; *g = (uint8_t)CLAMP(*g + (dir > 0 ? 5 : -5), GATE_MIN, GATE_MAX); return; }
    if (SETTING[m][i].by == BY_OCT) gc_page(m, dir);
    else gc_turn(m, SETTING[m][i].by, dir);
}

/* chords.c keeps these two to itself: is the scale a major one, and does a major chord on this root take a flat seventh */
static int harmony_major(void) { return !scale_has(0, H.scale, 3) || scale_has(0, H.scale, 4); }
static int harmony_dominant(int root, int q) {
    int t[8];
    chord_notes(0, q, t);
    if (t[1] == 3) return 0;
    if ((root - H.key + 12) % 12 == 7) return 1;
    return scale_has(H.key, H.scale, root) && scale_has(H.key, H.scale, (root + 10) % 12) && !scale_has(H.key, H.scale, (root + 11) % 12);
}

void gc_view(int m, GenView *v) {
    int val[GEN_SETS] = { 0 };
    memset(v, 0, sizeof *v);
    v->mode = m;
    switch (m) {
    case M_STEPS:
        seq_view(&v->e.seq);
        for (int i = 0; i < S4AV_TRACKS; i++) {
            const S4ATrackView *t = &v->e.seq.tr[i];
            put(v->name[i], 16, t->type ? DV_NAME[t->voice % NDV] : PART_NAME[t->part % NPARTS]);
        }
        put(v->info, sizeof v->info, "HEIGHT = VELOCITY");
        break;
    case M_BUBBLES: {
        S4APartView *p = &v->e.part;
        particles_view(p);
        v->box[0] = 6; v->box[1] = CY + 18; v->box[2] = 234; v->box[3] = CB - 10;   /* particles.c X0 Y0 X1 Y1 */
        v->scale_n = SCALES[H.scale].n;
        val[0] = p->world; val[1] = p->type; val[2] = p->octaves - 1;
        s4_fmt(v->title, sizeof v->title, "%d PARTICLES", p->count);
        put(v->info, sizeof v->info, "POSITION = PITCH");
        break;
    }
    case M_MOODS: {
        S4AMoodsView *c = &v->e.moods;
        moods_view(c);
        plain_n(c->roman, sizeof c->roman); plain_n(c->symbol, sizeof c->symbol);
        for (int i = 0; i < c->nprog && i < 16; i++) {   /* as the engine will play it, EXTENSIONS included */
            int root = (H.key + c->step_root[i]) % 12, next = (H.key + c->step_root[(i + 1) % c->nprog]) % 12, bass = PROGS[MC.prog].c[i].bass;
            int q = MC.colour ? quality_color(c->step_q[i], MC.colour, harmony_dominant(root, c->step_q[i])) : c->step_q[i];
            char b[24] = "";
            ChordInfo info;
            bass = bass < 0 ? -1 : (H.key + bass) % 12;
            chord_symbol(root, q, bass, H.key, b);
            put(v->name[i], 16, b);
            chord_analyse(H.key, harmony_major(), root, q, bass, next, &info);
            put(v->degree[i], 12, info.roman);
        }
        for (int i = 0; i < 12; i++) { char b[12] = ""; note_name(i, H.key, b, 0); put(v->name[16 + i], 16, b); }
        val[0] = MC.voicing; val[1] = MC.len; val[2] = MC.bass;
        put(v->title, sizeof v->title, c->has_chord ? FUNCTION_N[c->fn % COUNT(FUNCTION_N)] : "READY");
        put(v->info, sizeof v->info, PROGS[MC.prog].nerd);
        put(v->nickname, sizeof v->nickname, PROGS[MC.prog].normal);
        break;
    }
    case M_TUNES: {
        S4ATunesView *t = &v->e.tunes;
        tunes_view(t);
        val[0] = t->style; val[1] = t->phrase;
        if (t->len) s4_fmt(v->title, sizeof v->title, "%d-BAR PHRASE", t->len / (4 * GC_PPQN));
        else put(v->title, sizeof v->title, "READY");
        if (t->cur_note >= 0) {
            char b[12] = "";
            note_name(t->cur_note, H.key, b, 1);
            put(v->name[0], 16, b);
            s4_fmt(v->info, sizeof v->info, "NOTE %s", v->name[0]);
        }
        break;
    }
    case M_DICE: {
        S4ADiceView *d = &v->e.dice;
        dice_view(d);
        for (int i = 0; i < d->n && i < 32; i++) {
            char b[12] = "";
            note_name(scale_degree_note(H.key, H.scale, d->deg[i], (48 + (d->range <= 1 ? 12 : 0)) / 12), H.key, b, 1);
            put(v->name[i], 16, b);
        }
        val[0] = d->algo; val[1] = d->rate;
        s4_fmt(v->title, sizeof v->title, "%d STEPS", d->n);
        put(v->info, sizeof v->info, "DOTS = VELOCITY");
        break;
    }
    case M_BREAKS:
        breaks_view(&v->e.brk);
        val[0] = v->e.brk.n16 / 16 - 1;
        put(v->title, sizeof v->title, v->e.brk.name);
        put(v->info, sizeof v->info, v->e.brk.credit);
        break;
    }
    for (int i = 0; i < GEN_SETS && m >= 0 && m < NMODES && SETTING[m][i].label; i++) {
        const Setting *s = &SETTING[m][i];
        put(v->set_label[i], sizeof v->set_label[i], s->label);
        v->set_pct[i] = -1;
        if (s->by >= BY_GATE) { int g = g_gate[m][s->by - BY_GATE]; s4_fmt(v->set_value[i], sizeof v->set_value[i], "%d%%", g); v->set_pct[i] = (int8_t)((g - GATE_MIN) * 100 / (GATE_MAX - GATE_MIN)); }
        else put(v->set_value[i], sizeof v->set_value[i], s->name[CLAMP(val[i], 0, s->n - 1)]);
        v->nset = i + 1;
    }
}

/* The FM-1 edits a step while its white key is held. The cursor holds that key; letting it go would
 * switch the step, so it is dropped the way the FM-1 does it too: by turning SELECT away and back. */
static int seq_focus = -1;
static void seq_input(int select, uint32_t btn, uint32_t kdown, uint32_t kup) {
    Input in;
    memset(&in, 0, sizeof in);
    in.master = 4095;
    in.enc[E_SELECT] = (int16_t)select;
    in.btn = btn; in.keys = kdown;
    g_quiet = 1;
    E_STEPS.input(&in, btn, 0, kdown, kup);
    g_quiet = 0;
}
static void seq_goto(int track, int step) {      /* no step held, this track, this page of 16 */
    static S4ASeqView v;
    seq_input(1, 0, 0, 0); seq_input(-1, 0, 0, 0);
    seq_view(&v);
    if (track != v.sel) seq_input(track - v.sel, 0, 0, 0);
    for (int p = v.page; p < step / 16; p++) seq_input(0, BIT(B_OCTUP), 0, 0);
    for (int p = v.page; p > step / 16; p--) seq_input(0, BIT(B_OCTDN), 0, 0);
    seq_focus = -1;
}
int gc_seq_focused(void) { return seq_focus; }
void gc_seq_focus(int track, int step) {
    int want = track < 0 || track >= S4AV_TRACKS || step < 0 || step >= S4AV_STEPS ? -1 : track * S4AV_STEPS + step;
    if (want == seq_focus) return;
    if (want < 0) { seq_input(1, 0, 0, 0); seq_input(-1, 0, 0, 0); }
    else { seq_goto(track, step); seq_input(0, 0, BIT(WHITE_KEY[step & 15]), 0); }
    seq_focus = want;
}
void gc_seq_toggle(int track, int step) {
    if (track < 0 || track >= S4AV_TRACKS || step < 0 || step >= S4AV_STEPS) return;
    uint32_t key = BIT(WHITE_KEY[step & 15]);
    seq_goto(track, step);
    seq_input(0, 0, key, 0);
    seq_input(0, 0, 0, key);
}
void gc_seq_mute(int track) { seq_toggle_mute(track); }
int gc_seq_note(int track, int step, int *part) {
    static S4ASeqView v;
    if (track < 0 || track >= S4AV_TRACKS || step < 0 || step >= S4AV_STEPS) return -1;
    seq_view(&v);
    const S4AStepView *s = &v.st[track][step];
    int ch;
    *part = v.tr[track].part;
    if (!s->on) return -1;
    return v.tr[track].type ? out_drum_note(s->note % NDV, &ch) : CLAMP(s->note + v.tr[track].transpose, 0, 127);
}
