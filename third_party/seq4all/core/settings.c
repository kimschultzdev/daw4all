/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Kim Schultz
 * settings: defaults, storage (CRC-checked, a bad record falls back to defaults) and the Settings pages.
 * Controls on the pages: SELECT or K1 = row, ALGO or K2 = value, PRESET or K3 = page, K4 = the part
 * (PARTS) or the channel (DRUMS), REC = do it (action rows), a key = listen to the highlighted drum. */
#include "s4a.h"
#include "ui.h"
#include <stddef.h>

Settings S;
#define S_MAGIC 0x53344131u          /* "S4A1" */
#define S_VERSION 1

static const uint8_t GM_DRUMS[NDV] = {36, 38, 38, 37, 39, 42, 46, 51, 49, 45, 47, 50, 63, 70};
static const uint8_t PART_CH[NPARTS] = {0, 1, 2, 3, 4, 5, 6, 9};
const char *const PART_NAME[NPARTS] = {"LEAD", "BASS", "CHORDS", "BUBBLES", "DICE", "AUX A", "AUX B", "DRUMS"};

void settings_defaults(void)
{
    memset(&S, 0, sizeof S);
    S.magic = S_MAGIC;
    S.version = S_VERSION;
    S.size = sizeof S;
    S.ask_boot = 1;
    S.anim = ANIM_CALM;
    S.backlight = 3;
    S.leds = 1;
    S.clock_src = CLK_AUTO;
    S.clock_out = CLKOUT_PLAYING;
    S.clock_ports = PORT_ALL;
    S.transport_out = 1;
    S.launch_q = 2;
    S.keys_part = PART_LEAD;
    S.key_vel = 100;
    S.master_fn = MASTER_CC;
    S.master_cc = 74;
    S.master_part = PART_LEAD;
    S.drum_map = DMAP_GM;
    for (int i = 0; i < NDV; i++) { S.drum_note[i] = GM_DRUMS[i]; S.drum_ch[i] = 255; }
    S.ble_on = 1;
    S.capture_bars = 2;
    for (int p = 0; p < NPARTS; p++) {
        PartCfg *c = &S.part[p];
        c->ch = PART_CH[p];
        c->ports = PORT_ALL;
        c->lo = 0;
        c->hi = 127;
        c->vel_mode = VEL_PLAYED;
        c->vel_val = 100;
        c->gate = 90;
        c->prog = 128;
    }
}

static uint32_t s_crc(void) { return s4_crc32(&S, (int)offsetof(Settings, crc)); }
void settings_load(void)
{
    Settings t;
    int n = pf_store_load(OBJ_SETTINGS, &t, sizeof t);
    if (n == (int)sizeof t && t.magic == S_MAGIC && t.version == S_VERSION && t.size == sizeof t) {
        Settings keep = S;
        S = t;
        if (s_crc() == t.crc) return;
        S = keep;
    }
    settings_defaults();
}
static uint8_t dirty;
static uint32_t dirty_ms;
void settings_touch(void) { dirty = 1; dirty_ms = pf_ms(); }
int settings_dirty(void) { return dirty && pf_ms() - dirty_ms > 1500; }
void settings_save(void)
{
    S.crc = s_crc();
    pf_store_save(OBJ_SETTINGS, &S, sizeof S);
    dirty = 0;
}

/* ------------------------------------------------------------------ the pages --- */
enum { PG_NAMES, PG_LOOK, PG_PARTS, PG_DRUMS, PG_CLOCK, PG_KEYS, PG_CONNECT, PG_ABOUT, NPG };
static const char *const PG_TITLE[NPG][2] = {{"WORDS", "NAMING"}, {"LOOK", "LOOK"}, {"MIDI PARTS", "PARTS & CHANNELS"},
                                             {"DRUM NOTES", "DRUM MAP"}, {"CLOCK", "CLOCK & TRANSPORT"},
                                             {"KEYS & KNOB", "KEYS & MASTER"}, {"CONNECT", "CONNECT"}, {"ABOUT", "ABOUT"}};
static int page, row, part_sel, reset_armed;
static const char *const PORTS_NAME[8] = {"OFF", "USB", "BT", "USB+BT", "BT DEV", "USB+DEV", "BT+DEV", "ALL"};
static const char *const MAP_NAME[NDMAP] = {"GM", "TR-8S", "VOLCA BEATS", "CH PER VOICE", "CUSTOM"};
static const char *const LAUNCH_NAME[5] = {"NOW", "BEAT", "BAR", "2 BARS", "4 BARS"};

static void u8(uint8_t *v, int d, int lo, int hi)
{
    if (!d) return;
    int x = *v;
    enc_add(&x, d, lo, hi);
    *v = (uint8_t)x;
    settings_touch();
}
static void w8(uint8_t *v, int d, int n)
{
    if (!d) return;
    int x = *v;
    enc_wrap(&x, d, n);
    *v = (uint8_t)x;
    settings_touch();
}
static const char *yn(int v) { return v ? "ON" : "OFF"; }

/* row i of the page: apply d, describe it. Returns 0 past the last row. act = REC pressed on it. */
static int page_row(int pg, int i, int d, int act, const char **label, char *val)
{
    *label = "";
    val[0] = 0;
    switch (pg) {
    case PG_NAMES:
        switch (i) {
        case 0: w8(&S.nerd, d, 2); *label = NN("WORDS", "NAMES"); s4_strcpy(val, S.nerd ? "MUSIC NERD" : "NORMAL"); return 1;
        case 1: w8(&S.ask_boot, d, 2); *label = "ASK AT START"; s4_strcpy(val, S.ask_boot ? "YES" : "NO"); return 1;
        case 2: w8(&S.br_symbols, d, 2); *label = NN("CHORD WRITING", "CHORD SYMBOLS");
            s4_strcpy(val, S.br_symbols ? "BRASIL C7M" : "US Cmaj7"); return 1;
        case 3: w8(&S.solfege, d, 2); *label = "NOTE NAMES"; s4_strcpy(val, S.solfege ? "DO RE MI" : "C D E"); return 1;
        }
        return 0;
    case PG_LOOK:
        switch (i) {
        case 0: w8(&S.theme, d, NTHEMES); if (d) theme_set(S.theme); *label = "THEME"; s4_strcpy(val, THEMES[S.theme].name); return 1;
        case 1: w8(&S.anim, d, 3); *label = "MOVEMENT"; s4_strcpy(val, S.anim == ANIM_OFF ? "STILL" : S.anim == ANIM_CALM ? "CALM" : "FULL"); return 1;
        case 2: u8(&S.backlight, d, 1, 4); if (d) pf_backlight(S.backlight); *label = "BRIGHTNESS"; s4_fmt(val, 12, "%d / 4", S.backlight); return 1;
        case 3: w8(&S.leds, d, 2); *label = "BUTTON LIGHTS"; s4_strcpy(val, yn(S.leds)); return 1;
        }
        return 0;
    case PG_PARTS: {
        PartCfg *c = &S.part[part_sel];
        switch (i) {
        case 0: if (d) enc_wrap(&part_sel, d, NPARTS); *label = "PART"; s4_fmt(val, 12, "%d %s", part_sel + 1, PART_NAME[part_sel]); return 1;
        case 1: u8(&c->ch, d, 0, 15); *label = "CHANNEL"; s4_fmt(val, 12, "%d", c->ch + 1); return 1;
        case 2: w8(&c->ports, d, 8); *label = NN("SEND TO", "OUTPUT PORTS"); s4_strcpy(val, PORTS_NAME[c->ports & 7]); return 1;
        case 3: { int t = c->transpose; if (d) { enc_add(&t, d, -36, 36); c->transpose = (int8_t)t; settings_touch(); }
            *label = NN("SHIFT NOTES", "TRANSPOSE"); s4_fmt(val, 12, "%+d", c->transpose); return 1; }
        case 4: u8(&c->lo, enc_accel(d), 0, c->hi); *label = NN("LOWEST NOTE", "RANGE LOW"); note_name(c->lo, -1, val, 1); return 1;
        case 5: u8(&c->hi, enc_accel(d), c->lo, 127); *label = NN("HIGHEST NOTE", "RANGE HIGH"); note_name(c->hi, -1, val, 1); return 1;
        case 6: w8(&c->vel_mode, d, 3); *label = NN("STRENGTH", "VELOCITY");
            s4_strcpy(val, c->vel_mode == VEL_PLAYED ? "AS PLAYED" : c->vel_mode == VEL_FIXED ? "FIXED" : "SCALED"); return 1;
        case 7: u8(&c->vel_val, enc_accel(d), 1, 127); *label = c->vel_mode == VEL_FIXED ? NN("FIXED STRENGTH", "FIXED VELOCITY") : NN("STRENGTH %", "VELOCITY SCALE %");
            s4_fmt(val, 12, "%d", c->vel_val); return 1;
        case 8: u8(&c->gate, enc_accel(d) * 5, 10, 200); *label = NN("NOTE LENGTH %", "GATE %"); s4_fmt(val, 12, "%d%%", c->gate); return 1;
        case 9: u8(&c->prog, enc_accel(d), 0, 128);
            if (d && c->prog < 128) pf_midi(c->ports, (uint8_t)(0xC0 | c->ch), c->prog, 0);
            *label = NN("SOUND NUMBER", "PROGRAM CHANGE"); if (c->prog == 128) s4_strcpy(val, "OFF"); else s4_fmt(val, 12, "%d", c->prog + 1); return 1;
        case 10: w8(&c->mute, d, 2); if (d && c->mute) out_release_part(part_sel); *label = "MUTE"; s4_strcpy(val, yn(c->mute)); return 1;
        }
        return 0;
    }
    case PG_DRUMS:
        if (i == 0) { w8(&S.drum_map, d, NDMAP); *label = NN("DRUM MACHINE", "DRUM MAP"); s4_strcpy(val, MAP_NAME[S.drum_map]); return 1; }
        if (i <= NDV) {
            int v = i - 1, ch;
            if (d) {                                 /* editing a note: copy the map into CUSTOM first */
                if (S.drum_map != DMAP_CUSTOM) {
                    for (int k = 0; k < NDV; k++) { int c2; S.drum_note[k] = (uint8_t)out_drum_note(k, &c2); S.drum_ch[k] = 255; }
                    S.drum_map = DMAP_CUSTOM;
                }
                u8(&S.drum_note[v], d, 0, 127);
            }
            int n = out_drum_note(v, &ch);
            *label = DV_NAME[v];
            char nn[8];
            note_name(n, -1, nn, 1);
            s4_fmt(val, 16, "%d %s c%d", n, nn, ch + 1);
            return 1;
        }
        return 0;
    case PG_CLOCK:
        switch (i) {
        case 0: w8(&S.clock_src, d, NCLKSRC); *label = NN("FOLLOW TEMPO FROM", "CLOCK SOURCE");
            { static const char *const n[NCLKSRC] = {"NOBODY", "ANYONE", "USB", "BLUETOOTH", "MIDI IN JACK"};
              static const char *const m[NCLKSRC] = {"INTERNAL", "AUTO", "USB", "BLE", "TRS IN"};
              s4_strcpy(val, NN(n, m)[S.clock_src]); }
            return 1;
        case 1: w8(&S.clock_out, d, 3); *label = NN("SEND TEMPO", "CLOCK OUT");
            s4_strcpy(val, S.clock_out == CLKOUT_OFF ? "OFF" : S.clock_out == CLKOUT_PLAYING ? "WHEN PLAYING" : "ALWAYS"); return 1;
        case 2: w8(&S.clock_ports, d, 8); *label = NN("SEND TEMPO TO", "CLOCK PORTS"); s4_strcpy(val, PORTS_NAME[S.clock_ports & 7]); return 1;
        case 3: w8(&S.transport_out, d, 2); *label = NN("SEND PLAY/STOP", "START/STOP OUT"); s4_strcpy(val, yn(S.transport_out)); return 1;
        case 4: w8(&S.thru, d, 2); *label = "MIDI THRU"; s4_strcpy(val, yn(S.thru)); return 1;
        case 5: w8(&S.launch_q, d, 5); *label = NN("CHANGES START ON", "LAUNCH QUANTISE"); s4_strcpy(val, LAUNCH_NAME[S.launch_q % 5]); return 1;
        case 6: if (d) clock_set_bpm10(T.bpm10 + enc_accel(d) * 10); *label = NN("SPEED", "TEMPO");
            s4_fmt(val, 12, "%d.%d", T.bpm10 / 10, T.bpm10 % 10); return 1;
        case 7: { int sw = T.swing; if (d) { enc_add(&sw, d, 50, 75); T.swing = (uint8_t)sw; } *label = "SWING"; s4_fmt(val, 12, "%d%%", T.swing); return 1; }
        }
        return 0;
    case PG_KEYS:
        switch (i) {
        case 0: w8(&S.keys_part, d, NPARTS); *label = NN("KEYS PLAY", "KEYBOARD PART"); s4_strcpy(val, PART_NAME[S.keys_part]); return 1;
        case 1: w8(&S.key_vel_fixed, d, 2); *label = NN("KEY STRENGTH", "KEY VELOCITY"); s4_strcpy(val, S.key_vel_fixed ? "FIXED" : "TOUCH"); return 1;
        case 2: u8(&S.key_vel, enc_accel(d), 1, 127); *label = NN("FIXED STRENGTH", "FIXED VELOCITY"); s4_fmt(val, 12, "%d", S.key_vel); return 1;
        case 3: w8(&S.master_fn, d, 3); *label = "MASTER KNOB";
            s4_strcpy(val, S.master_fn == MASTER_OFF ? "OFF" : S.master_fn == MASTER_CC ? NN("SYNTH KNOB", "CC OUT") : NN("ENERGY", "VELOCITY SCALE")); return 1;
        case 4: u8(&S.master_cc, enc_accel(d), 0, 127); *label = NN("WHICH SYNTH KNOB", "MASTER CC#");
            s4_fmt(val, 12, "CC %d%s", S.master_cc, S.master_cc == 74 ? " FILTER" : S.master_cc == 1 ? " MOD" : ""); return 1;
        case 5: w8(&S.master_part, d, NPARTS); *label = NN("ON PART", "MASTER CC PART"); s4_strcpy(val, PART_NAME[S.master_part]); return 1;
        case 6: { static const uint8_t b[3] = {1, 2, 4}; int k = S.capture_bars >= 4 ? 2 : S.capture_bars >= 2 ? 1 : 0;
            if (d) { enc_add(&k, d, 0, 2); S.capture_bars = b[k]; settings_touch(); }
            *label = NN("REC GRABS", "CAPTURE LENGTH"); s4_fmt(val, 12, "%d BAR%s", S.capture_bars, S.capture_bars > 1 ? "S" : ""); return 1; }
        case 7: w8(&S.stop_others, d, 2); *label = NN("OPENING A MODE", "ENGINE FOCUS");
            s4_strcpy(val, S.stop_others ? NN("STOPS OTHERS", "SOLO") : NN("KEEPS OTHERS", "LAYER")); return 1;
        }
        return 0;
    case PG_CONNECT:
        switch (i) {
        case 0: if (d) { S.ble_on = d > 0; pf_ble_enable(S.ble_on); settings_touch(); }
            *label = "BLUETOOTH"; s4_strcpy(val, !S.ble_on ? "OFF" : pf_ble_connected() ? "CONNECTED" : "ON"); return 1;
        case 1: if (d) { S.usb_host = d > 0; pf_usb_host(S.usb_host); settings_touch(); }
            *label = NN("USB SYNTH (HOST)", "USB HOST");
            { int st = pf_usb_host_state(); s4_strcpy(val, !S.usb_host ? "OFF" : st == 2 ? "CONNECTED" : "LOOKING"); }
            return 1;
        case 2: *label = "  DEVICE"; { const char *n = pf_usb_host_name(); s4_strncpy(val, n && *n ? n : "-", 15); val[15] = 0; } return 1;
        case 3: { int b = pf_battery(); *label = "BATTERY";
            if (b < 0) s4_strcpy(val, "?"); else if (b == 4) s4_strcpy(val, "USB POWER"); else s4_fmt(val, 12, "%d / 3", b); return 1; }
        case 4: { int st = pf_bledev_state();
            if (act) { if (st == 3) pf_bledev_disconnect(); else pf_bledev_scan(st != 1); }
            *label = NN("BT SYNTH", "BLE CENTRAL");
            s4_strcpy(val, st == 0 ? "REC: SEARCH" : st == 1 ? "SEARCHING" CH_DOTS : st == 2 ? "CONNECTING" : "READY");
            return 1; }
        default: {                                   /* the devices found, last so the list can end early */
            char nm[24];
            if (i > 8 || !pf_bledev_found(i - 5, nm)) return 0;
            if (act) pf_bledev_connect(i - 5);
            *label = "  REC TO CONNECT"; s4_strncpy(val, nm, 15); val[15] = 0;
            return 1; }
        }
    case PG_ABOUT:
        switch (i) {
        case 0: *label = S4A_NAME " " S4A_VERSION; s4_strcpy(val, "GPL-3.0+"); return 1;
        case 1: *label = "MADE BY"; s4_strcpy(val, S4A_CREDIT); return 1;
        case 2: *label = "INSTAGRAM"; s4_strcpy(val, S4A_CREDIT2); return 1;
        case 3: *label = "WEB"; s4_strcpy(val, S4A_CREDIT3); return 1;
        case 4: *label = "BUGS? DM ON"; s4_strcpy(val, S4A_CREDIT2); return 1;
        case 5: *label = "BUILT ON"; s4_strcpy(val, "fm1-base"); return 1;
        case 6:
            if (act) {
                if (reset_armed) { settings_defaults(); theme_set(0); settings_touch(); reset_armed = 0; toast("SETTINGS", "BACK TO DEFAULTS"); }
                else { reset_armed = 1; toast("REC AGAIN", "TO RESET ALL"); }
            }
            *label = "RESET SETTINGS"; s4_strcpy(val, reset_armed ? "REC = YES" : "REC"); return 1;
        }
        return 0;
    }
    return 0;
}
static int page_rows(int pg)
{
    const char *l;
    char v[24];
    int n = 0;
    while (n < 32 && page_row(pg, n, 0, 0, &l, v)) n++;
    return n;
}

void settings_page_open(void) { reset_armed = 0; }

void settings_page_input(const Input *in, uint32_t pressed, uint32_t kdown)
{
    int dsel = in->enc[E_SELECT] + in->enc[E_K1], dval = in->enc[E_ALGO] + in->enc[E_K2], dpg = in->enc[E_PRESET] + in->enc[E_K3];
    const char *l;
    char v[24];
    if (dpg) { enc_wrap(&page, dpg, NPG); row = 0; reset_armed = 0; }
    int n = page_rows(page);
    if (dsel) row = CLAMP(row + dsel, 0, n - 1);
    if (dval) page_row(page, row, dval, 0, &l, v);
    if (in->enc[E_K4]) {
        if (page == PG_PARTS) enc_wrap(&part_sel, in->enc[E_K4], NPARTS);
        if (page == PG_DRUMS && row > 0 && S.drum_map == DMAP_CUSTOM) {
            int c = S.drum_ch[row - 1] > 15 ? 16 : S.drum_ch[row - 1];
            enc_add(&c, in->enc[E_K4], 0, 16);
            S.drum_ch[row - 1] = (uint8_t)(c == 16 ? 255 : c);
            settings_touch();
        }
    }
    if (pressed & BIT(B_REC)) page_row(page, row, 0, 1, &l, v);
    if (kdown && page == PG_DRUMS && row > 0) out_live_drum(row - 1, 100);
}

void settings_page_knobs(KnobBar *kb)
{
    char v[24];
    const char *l;
    kb->color = TH->accent;
    ui_knob_val(kb, 0, "ROW", "", 0);
    s4_fmt(kb->value[0], 12, "%d", row + 1);
    page_row(page, row, 0, 0, &l, v);
    v[11] = 0;
    ui_knob_val(kb, 1, "VALUE", v, 50);
    ui_knob_val(kb, 2, "PAGE", PG_TITLE[page][0], (page * 100) / (NPG - 1));
    if (page == PG_PARTS) ui_knob_val(kb, 3, "PART", PART_NAME[part_sel], part_sel * 100 / 7);
    else if (page == PG_DRUMS) ui_knob_val(kb, 3, "CHANNEL", S.drum_map == DMAP_CUSTOM ? "EDIT" : "-", 0);
    else ui_knob_val(kb, 3, "", "", 0);
}

void settings_page_draw(void)
{
    ui_header(PG_TITLE[page][S.nerd], "SETTINGS", TH->accent);
    ui_dots(120, CY + 19, NPG, page, TH->accent);
    int n = page_rows(page), vis = 9, rh = 17, y0 = CY + 26;
    int first = CLAMP(row - vis / 2, 0, MAX(0, n - vis));
    ui_panel(4, y0 - 3, 232, MIN(n, vis) * rh + 6);
    for (int i = first; i < n && i < first + vis; i++) {
        const char *l;
        char v[24];
        page_row(page, i, 0, 0, &l, v);
        ui_row(y0 + (i - first) * rh, rh, l, v, i == row, TH->accent);
    }
    if (page == PG_ABOUT) {
        int y = y0 + n * rh + 8;
        gfx_heart(120 - 40, y + 6, 5, RGB(255, 80, 130));
        gfx_text_c(124, y + 2, "made for live sets", 1, ui_ink());
    }
}
