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
#include <string.h>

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

/* ---- what the core asks of a platform ---------------------------------------------------- */
uint32_t pf_ms(void) { return now_ms; }
void pf_midi(uint32_t ports, uint8_t st, uint8_t d1, uint8_t d2) {
    (void)ports;
    int type = st & 0xF0;
    if (!g_note || (type != 0x90 && type != 0x80)) return;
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
        if (e && e->running && e->pulse) { out_src = e->src; e->pulse(p); }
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
    S.clock_src = CLK_INTERNAL;           /* daw4all is the clock */
    S.clock_out = CLKOUT_OFF;
    S.transport_out = 0;
    S.thru = 0;
    S.stop_others = 0;
    for (int p = 0; p < NPARTS; p++) { S.part[p].ports = PORT_USB; S.part[p].mute = 0; S.part[p].prog = 128; }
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
void gc_set_nerd(int nerd) { S.nerd = (uint8_t)(nerd != 0); }

void gc_start(uint32_t p) { clock_follow_start(p); }
void gc_stop(void) { clock_stop(); }
int  gc_playing(void) { return T.running; }
void gc_pulse(uint32_t p) { clock_follow(p); }
void gc_bg(uint32_t ms) {
    now_ms = ms;
    for (int m = 0; m < NMODES; m++) if (ENG[m] && ENG[m]->running && ENG[m]->bg) ENG[m]->bg(now_ms);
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
}
/* knob 0..3 = K1..K4, 4 = SELECT, 5 = ALGO, 6 = PRESET (the FM-1's seven encoders) */
void gc_turn(int m, int knob, int delta) {
    static const int ENC[7] = { E_K1, E_K2, E_K3, E_K4, E_SELECT, E_ALGO, E_PRESET };
    if (m < 0 || m >= NMODES || !ENG[m] || !ENG[m]->input || knob < 0 || knob > 6) return;
    Input in;
    memset(&in, 0, sizeof in);
    in.enc[ENC[knob]] = (int16_t)delta;
    in.master = 4095;
    ENG[m]->input(&in, 0, 0, 0, 0);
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
    return S.nerd ? ENG[m]->tricks[t].nerd : ENG[m]->tricks[t].normal;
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
        if (m < NMODES && ENG[m] && ENG[m]->load) ENG[m]->load(b + n, l);
        n += l;
    }
}
